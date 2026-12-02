// ============================================================================
// ファイルの役割: タイトル画面や導入の後ろに映す森（説明は ForestBackdrop.h を参照）。
// ============================================================================

#include "ForestBackdrop.h"
#include "MathUtility.h"

#include "Camera.h"
#include "ForestGrass.h"
#include "ForestLightning.h"
#include "ForestScene.h"
#include "Game.h"
#include "Player.h"
#include "PostProcess.h"
#include "SceneLayoutBuilder.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace
{
    // 場面が切り替わった瞬間の画面の乱れが消える秒数
    constexpr float CutNoiseSeconds = 0.6f;
    // 草むらを通る「見えない何か」が草を押し倒す半径
    constexpr float UnseenWalkerRadius = 10.0f;
    // 稲光：場面に入ってから光り始める時刻（秒。2回目は1回目のすぐ後のもう一度の瞬き、3回目は少し後）、
    // 立ち上がる時間・光っている時間、照らす範囲・色・一番明るいときの強さ（森の場面の稲光と同じ光）
    constexpr float LightningStartTimes[] = { 4.2f, 4.62f, 10.4f };
    constexpr float LightningRiseSeconds = 0.05f;
    constexpr float LightningFlashSeconds = 0.42f;
    constexpr float LightningRange = 285.0f;
    const Vector3 LightningColor(0.67f, 0.82f, 1.0f);
    constexpr float LightningStrength = 1.8f;
    // 稲光の少し前から、光り終わってこの秒数の後まで、懐中電灯がちらついて消える（稲光だけで照らされ、影がくっきり落ちる）
    constexpr float FlashlightDropBefore = 0.08f;
    constexpr float FlashlightDropAfter = 0.55f;
}

namespace
{
}

void ForestBackdrop::Init(const std::vector<Shot>& shots, bool loop)
{
    m_Shots = shots;
    m_Loop = loop;
    // 森は、森の場面（ForestScene）と同じ作り方で作っている
    Core::Game* game = Core::Game::GetInstance();
    ForestScene::ApplyAtmosphere();
    const PropLayout layout = ForestScene::LoadLayout();
    SceneLayoutBuilder builder(*game, m_ObjectNames);
    ForestScene::World world = ForestScene::BuildWorld(builder, layout);
    m_Player = world.PlayerObject;
    m_Grass = world.Grass;
    m_Props = std::move(world.Props);
    m_Lightning = builder.Create<ForestLightning>("BackdropLightning");
    m_Lightning->SetLight(LightningRange, LightningColor);

    // プレイヤーは入力を読まず、位置と視点の向きはここから動かす（マウスと矢印キーでも視点を回さない）
    m_Player->SetAttractMode(true);
    game->GetCamera()->SetMouseLookEnabled(false);
    game->GetCamera()->SetArrowKeyLookEnabled(false);
    m_ShotIndex = 0;
    m_ShotTime = 0.0f;
    m_Time = 0.0f;
    m_CutNoise = 1.0f;
    ApplyCamera();
    m_Player->Update();
}

void ForestBackdrop::ApplyCamera()
{
    if (m_Shots.empty() || m_Player == nullptr)
    {
        return;
    }
    const Shot& shot = m_Shots[static_cast<std::size_t>(m_ShotIndex)];
    const float progress = MathUtility::SmoothStep01(m_ShotTime / shot.Seconds);
    if (shot.Curved)
    {
        // 2次のベジェ曲線：B(t) = (1−t)²·From + 2(1−t)t·Via + t²·To。Via の方へふくらんだ弧を、なめらかに進む
        const float rest = 1.0f - progress;
        m_Player->SetPosition(shot.From * (rest * rest) + shot.Via * (2.0f * rest * progress) + shot.To * (progress * progress));
    }
    else
    {
        m_Player->SetPosition(Vector3::Lerp(shot.From, shot.To, progress));
    }
    // 手持ちのカメラのように、ほんの少し揺らしている
    constexpr float SlowSwayRadiansPerSecond = 0.7f;
    constexpr float FastSwayRadiansPerSecond = 1.9f;
    constexpr float SlowSwayAmplitude = 0.012f;
    constexpr float FastSwayAmplitude = 0.004f;
    const float sway = std::sin(m_Time * SlowSwayRadiansPerSecond) * SlowSwayAmplitude +
        std::sin(m_Time * FastSwayRadiansPerSecond) * FastSwayAmplitude;
    Camera* camera = Core::Game::GetInstance()->GetCamera();
    camera->SetCameraDirection(shot.YawFrom + (shot.YawTo - shot.YawFrom) * progress + sway);
    camera->SetCameraPitch(shot.PitchFrom + (shot.PitchTo - shot.PitchFrom) * progress + sway * 0.5f);
    // 懐中電灯の電池が切れないようにしている
    m_Player->RefillBattery();
}

void ForestBackdrop::Update(float deltaTime)
{
    if (m_Shots.empty() || m_Player == nullptr)
    {
        return;
    }
    m_Time += deltaTime;
    m_ShotTime += deltaTime;
    const float shotSeconds = m_Shots[static_cast<std::size_t>(m_ShotIndex)].Seconds;
    if (m_ShotTime >= shotSeconds)
    {
        const bool last = m_ShotIndex + 1 >= static_cast<int>(m_Shots.size());
        if (last && !m_Loop)
        {
            // 最後の場面の終わりで止めている
            m_ShotTime = shotSeconds;
        }
        else
        {
            m_ShotTime = 0.0f;
            m_ShotIndex = last ? 0 : m_ShotIndex + 1;
            // 電波が途切れたように切り替える。森の演出も作り直し、消えた街灯や窓の明かりを戻して、また起きるようにしている
            m_CutNoise = 1.0f;
            m_Events = ForestEvents{};
        }
    }
    ApplyCamera();
    m_CutNoise = (std::max)(0.0f, m_CutNoise - deltaTime / CutNoiseSeconds);
    m_Events.Update(deltaTime, m_Player->GetPosition(), m_Props);
    UpdateLightning();
    if (m_Grass != nullptr)
    {
        m_Grass->SetUnseenWalker(m_Events.GetWalkerPosition(), UnseenWalkerRadius, m_Events.GetWalkerStrength());
    }
}

void ForestBackdrop::UpdateLightning()
{
    if (m_Lightning == nullptr)
    {
        return;
    }
    float flash = 0.0f;
    bool flashlightDropped = false;
    if (m_Shots[static_cast<std::size_t>(m_ShotIndex)].Lightning)
    {
        // 立ち上がりだけ鋭く、後半は滑らかに消す（森の場面の稲光と同じ光り方）。重なった瞬きは明るい方を使う
        for (const float start : LightningStartTimes)
        {
            const float time = m_ShotTime - start;
            if (time >= -FlashlightDropBefore && time <= LightningFlashSeconds + FlashlightDropAfter)
            {
                flashlightDropped = true;
            }
            if (time < 0.0f || time > LightningFlashSeconds)
            {
                continue;
            }
            const float rise = (std::min)(1.0f, time / LightningRiseSeconds);
            const float tail = (std::min)(1.0f, (LightningFlashSeconds - time) / (LightningFlashSeconds - LightningRiseSeconds));
            flash = (std::max)(flash, rise * tail * tail);
        }
    }
    if (m_Player != nullptr)
    {
        m_Player->SetFlashlightOn(!flashlightDropped);
    }
    m_Lightning->SetPosition(m_LightningPosition);
    m_Lightning->SetStrength(LightningStrength * flash);
    // 光っている間だけ、稲光の位置から影を撮り、テープ・柱・草・研究所の影を、手前の濡れた地面へ一斉に落としている
    if (flash > 0.0f)
    {
        Core::Game::GetInstance()->RequestEventShadowLight(m_LightningPosition, LightningRange);
    }
}

void ForestBackdrop::Uninit()
{
    Core::Game* game = Core::Game::GetInstance();
    if (game == nullptr)
    {
        return;
    }
    ForestScene::RestoreAtmosphere();
    game->GetPostProcess()->SetSignalInterference(0.0f);
    game->GetPostProcess()->SetPresenceStatic(0.0f);
    game->GetCamera()->SetMouseLookEnabled(true);
    game->GetCamera()->SetArrowKeyLookEnabled(true);
    for (const std::string& name : m_ObjectNames)
    {
        game->DestroyObj(name);
    }
    m_ObjectNames.clear();
    m_Player = nullptr;
    m_Grass = nullptr;
    m_Lightning = nullptr;
}
