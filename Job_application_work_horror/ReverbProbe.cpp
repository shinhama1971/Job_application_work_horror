// ============================================================================
// ファイルの役割: 聞き手のいる場所の広さから、音の響き方を決めている（説明は ReverbProbe.h を参照）。
// ============================================================================

#include "ReverbProbe.h"
#include "MathUtility.h"
#include "Renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

using namespace DirectX::SimpleMath;

namespace
{
    // 水平に飛ばす光線の数（向かい合う2本を組にするので偶数）と、調べる一番遠い距離（1メートル ≒ 24 なので約25メートル）
    constexpr int RayCount = 16;
    constexpr int OppositeOffset = RayCount / 2;
    constexpr float MaxProbeDistance = 600.0f;
    // 光線の向きが軸とほぼ平行なときに、0で割らないための下限
    constexpr float MinDirectionComponent = 0.00001f;
    // 部屋の形がない所（外の森など）の響き：少しだけ送り、短く、最初の反射は遠い
    constexpr ReverbEnvironment OutdoorReverb{ 0.06f, 0.8f, 40.0f, 100.0f };
    // 壁に当たらない光線の割合がこれより多いと、外とみなす
    constexpr float OutdoorOpenFraction = 0.75f;
    // 響きの長さ：最低の秒数＋平均の距離に比例する分（広い部屋ほど長い）、細長さで足す分（細長さの上限まで）、上限と下限
    constexpr float DecayBaseSeconds = 0.35f;
    constexpr float DecaySecondsPerDistance = 1.0f / 110.0f;
    constexpr float ElongationStart = 2.5f;
    constexpr float DecaySecondsPerElongation = 0.15f;
    constexpr float MaxElongation = 10.0f;
    constexpr float MinDecaySeconds = 0.3f;
    constexpr float MaxDecaySeconds = 3.8f;
    // 送る量：基準＋囲まれている割合の分＋細長さの分（上限）
    constexpr float SendBase = 0.15f;
    constexpr float SendEnclosed = 0.18f;
    constexpr float SendElongation = 0.10f;
    constexpr float MaxSend = 0.6f;
    // 一番近い壁までの距離から、最初の反射が返るまでの遅れを求める（行って帰る距離 ÷ 音の速さ）。
    // 1メートル ≒ 24、音の速さ 343 メートル毎秒。遅れの上限と下限（ミリ秒）
    constexpr float UnitsPerMeter = 24.0f;
    constexpr float SpeedOfSound = 343.0f;
    constexpr float RoundTrip = 2.0f;
    constexpr float MillisecondsPerSecond = 1000.0f;
    constexpr float MinReflectionsDelayMs = 1.0f;
    constexpr float MaxReflectionsDelayMs = 80.0f;
    // 部屋の大きさ（フィート）：平均の距離をメートル、フィートへ直す。上限と下限
    constexpr float FeetPerMeter = 3.28f;
    constexpr float MinRoomSizeFeet = 3.0f;
    constexpr float MaxRoomSizeFeet = 100.0f;

    // 2次元の光線（origin から direction へ）が、長方形（中心 center・半分の大きさ half）に当たる距離。当たらなければ無限大
    float IntersectRect(const Vector2& origin, const Vector2& direction, const Vector2& center, const Vector2& half)
    {
        float nearest = 0.0f;
        float farthest = std::numeric_limits<float>::infinity();
        const float originAxis[2] = { origin.x, origin.y };
        const float directionAxis[2] = { direction.x, direction.y };
        const float minimum[2] = { center.x - half.x, center.y - half.y };
        const float maximum[2] = { center.x + half.x, center.y + half.y };
        for (int axis = 0; axis < 2; ++axis)
        {
            if (std::abs(directionAxis[axis]) < MinDirectionComponent)
            {
                // 軸と平行な光線は、その軸の範囲の外なら当たらない
                if (originAxis[axis] < minimum[axis] || originAxis[axis] > maximum[axis])
                {
                    return std::numeric_limits<float>::infinity();
                }
                continue;
            }
            float t0 = (minimum[axis] - originAxis[axis]) / directionAxis[axis];
            float t1 = (maximum[axis] - originAxis[axis]) / directionAxis[axis];
            if (t0 > t1)
            {
                std::swap(t0, t1);
            }
            nearest = (std::max)(nearest, t0);
            farthest = (std::min)(farthest, t1);
            if (nearest > farthest)
            {
                return std::numeric_limits<float>::infinity();
            }
        }
        // 聞き手が長方形の中にいる（壁の中）ときは、その長方形を数えない
        return nearest > 0.0f ? nearest : std::numeric_limits<float>::infinity();
    }
}

ReverbEnvironment ReverbProbe::Measure(const Vector3& listener, const ROOM_OCCLUSION_BUFFER& room)
{
    if (room.BoxCount == 0)
    {
        return OutdoorReverb;
    }

    const Vector2 origin(listener.x, listener.z);
    std::array<float, RayCount> distances{};
    int openRays = 0;
    for (int ray = 0; ray < RayCount; ++ray)
    {
        const float angle = MathUtility::TwoPi * static_cast<float>(ray) / static_cast<float>(RayCount);
        const Vector2 direction(std::cos(angle), std::sin(angle));
        float hit = MaxProbeDistance;
        for (unsigned int index = 0; index < room.BoxCount; ++index)
        {
            const Vector4& box = room.Boxes[index];
            hit = (std::min)(hit, IntersectRect(origin, direction, Vector2(box.x, box.y), Vector2(box.z, box.w)));
        }
        if (hit >= MaxProbeDistance)
        {
            ++openRays;
        }
        distances[static_cast<std::size_t>(ray)] = hit;
    }

    const float openFraction = static_cast<float>(openRays) / static_cast<float>(RayCount);
    if (openFraction > OutdoorOpenFraction)
    {
        return OutdoorReverb;
    }

    // 平均の距離（広さ）、一番近い壁、向かい合う2本の長さの最大と最小（細長さ）
    float sum = 0.0f;
    float nearest = MaxProbeDistance;
    float longestSpan = 0.0f;
    float shortestSpan = std::numeric_limits<float>::infinity();
    for (int ray = 0; ray < RayCount; ++ray)
    {
        const float distance = distances[static_cast<std::size_t>(ray)];
        sum += distance;
        nearest = (std::min)(nearest, distance);
        if (ray < OppositeOffset)
        {
            const float span = distance + distances[static_cast<std::size_t>(ray + OppositeOffset)];
            longestSpan = (std::max)(longestSpan, span);
            shortestSpan = (std::min)(shortestSpan, span);
        }
    }
    const float meanDistance = sum / static_cast<float>(RayCount);
    const float elongation = (std::min)(longestSpan / (std::max)(shortestSpan, 1.0f), MaxElongation);
    const float enclosed = 1.0f - openFraction;

    ReverbEnvironment environment;
    // 広い部屋ほど長く、細長い廊下ほどさらに長く響く（廊下の奥まで音が往復するため）
    environment.DecaySeconds = (std::clamp)(
        DecayBaseSeconds + meanDistance * DecaySecondsPerDistance +
            (std::max)(elongation - ElongationStart, 0.0f) * DecaySecondsPerElongation,
        MinDecaySeconds, MaxDecaySeconds);
    environment.SendLevel = (std::min)(
        SendBase + SendEnclosed * enclosed + SendElongation * (elongation / MaxElongation), MaxSend);
    environment.ReflectionsDelayMs = (std::clamp)(
        nearest / UnitsPerMeter * RoundTrip / SpeedOfSound * MillisecondsPerSecond,
        MinReflectionsDelayMs, MaxReflectionsDelayMs);
    environment.RoomSizeFeet = (std::clamp)(meanDistance / UnitsPerMeter * FeetPerMeter, MinRoomSizeFeet, MaxRoomSizeFeet);
    return environment;
}
