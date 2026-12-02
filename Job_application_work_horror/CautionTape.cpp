// ============================================================================
// ファイルの役割: 研究所の前の「立入禁止」のテープの、布の計算と描画（説明は CautionTape.h を参照）
// ============================================================================

#include "CautionTape.h"

#include "Application.h"
#include "Game.h"
#include "Player.h"
#include "ShadowMap.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

namespace
{
    // 帯の幅（ゲームの1単位は約4cm。目の高さが地面から40）
    constexpr float TapeWidth = 1.7f;
    // 画像（1024×128）を1回貼る長さ。幅の8倍にすると文字がつぶれない
    constexpr float TextureRepeatLength = TapeWidth * 8.0f;
    // 計算の刻み（秒）と、1フレームで進める最大の回数（重いフレームで計算が追いつかなくなるのを防ぐ）
    constexpr float StepSeconds = 1.0f / 120.0f;
    constexpr int MaxStepsPerFrame = 6;
    // 拘束をくり返し満たす回数（多いほど伸びにくい）
    constexpr int SolverIterations = 12;
    // 拘束の硬さ：縦・横は完全に、斜めは少し柔らかく、曲げはかなり柔らかく（薄いテープなので）
    constexpr float StretchStiffness = 1.0f;
    constexpr float ShearStiffness = 0.7f;
    constexpr float BendStiffness = 0.06f;
    // 重力（1単位 約4cm なので、9.8m/s² は約230単位/s²）と、速さの減り方（空気の抵抗）
    constexpr float Gravity = 230.0f;
    constexpr float VelocityDamping = 0.992f;
    // 風：吹く向き（研究所から小道へ、少し横から）・ふだんの速さ・突風で足す速さ・細かい乱れの速さ（単位/秒）
    const Vector3 WindDirection = Vector3(0.55f, 0.0f, -0.83f);
    constexpr float WindBaseSpeed = 70.0f;
    constexpr float WindGustSpeed = 150.0f;
    constexpr float WindTurbulenceSpeed = 55.0f;
    // 突風と乱れの揺らぎの速さ（ラジアン/秒）と、場所による乱れの細かさ（ラジアン/単位）
    constexpr float GustSlowRate = 0.53f;
    constexpr float GustFastRate = 1.7f;
    constexpr float TurbulenceTimeRate = 4.1f;
    constexpr float TurbulenceSpaceRate = 0.21f;
    // 面が受ける風の強さ（相対速度1あたりの加速度）
    constexpr float AeroStrength = 3.4f;
    // 面に沿って流れる風が帯を引く強さ（表面の摩擦。これがあるので、ちぎれた帯が風下へ吹き流される）
    constexpr float SkinFriction = 0.35f;
    // 雨粒：この刻みの数ごとに1粒当て、下向きにこの速さだけはじく（単位/秒）
    constexpr std::uint32_t RaindropInterval = 3;
    constexpr float RaindropKick = 9.0f;
    // 地面と柱の表面からの、わずかな浮き（帯の厚み）と、触れたときに横へ滑る速さを残す割合（摩擦）
    constexpr float SurfaceClearance = 0.15f;
    constexpr float ContactFriction = 0.35f;
    // プレイヤーの体（足元から頭までの縦の円柱）の半径と高さ。歩いて通ると、テープを押しのける
    constexpr float PlayerBodyRadius = 5.0f;
    constexpr float PlayerBodyHeight = 44.0f;
    // 乱数（番号から決まった値を作る）の係数
    constexpr std::uint32_t HashMultiplierA = 0x9E3779B1u;
    constexpr std::uint32_t HashMultiplierB = 0x85EBCA77u;
    constexpr float HashToUnit = 1.0f / 4294967295.0f;
    // 濡れたビニールの照り
    constexpr float TapeShininess = 48.0f;
    const Color TapeDiffuse = Color(1.0f, 1.0f, 1.0f, 1.0f);
    const Color TapeSpecular = Color(0.55f, 0.55f, 0.5f, 1.0f);

    float HashUnit(std::uint32_t value)
    {
        value ^= value >> 16;
        value *= HashMultiplierA;
        value ^= value >> 13;
        value *= HashMultiplierB;
        value ^= value >> 16;
        return static_cast<float>(value) * HashToUnit;
    }
}

void CautionTape::Init()
{
    m_Particles.assign(ParticleCount, Particle{});
    m_Acceleration.assign(ParticleCount, Vector3::Zero);

    // 表と裏で別の頂点（法線の向きが逆）を持たせ、どちらから見ても正しく照らされるようにしている
    m_Vertices.assign(static_cast<std::size_t>(ParticleCount) * 2, VERTEX_3D{});
    m_Indices.clear();
    for (int column = 0; column < Segments; ++column)
    {
        const unsigned int a = static_cast<unsigned int>(IndexOf(column, 0));
        const unsigned int b = static_cast<unsigned int>(IndexOf(column, 1));
        const unsigned int c = static_cast<unsigned int>(IndexOf(column + 1, 0));
        const unsigned int d = static_cast<unsigned int>(IndexOf(column + 1, 1));
        // 表：面の向き（縦の向き × 幅の向き）から見て時計回り
        m_Indices.insert(m_Indices.end(), { a, c, b, c, d, b });
        // 裏：裏の頂点で逆回り
        const unsigned int back = static_cast<unsigned int>(ParticleCount);
        m_Indices.insert(m_Indices.end(), { a + back, b + back, c + back, c + back, b + back, d + back });
    }
    m_VertexBuffer.Create(m_Vertices);
    m_IndexBuffer.Create(m_Indices);

    m_Shader.CreateRequired("shader/litTextureVS.hlsl", "shader/litTexturePS.hlsl");
    m_Texture.Load("assets/texture/caution_tape.png");
    MATERIAL material{};
    material.Diffuse = TapeDiffuse;
    material.Ambient = TapeDiffuse;
    material.Specular = TapeSpecular;
    material.Shininess = TapeShininess;
    material.TextureEnable = TRUE;
    m_Material = std::make_unique<Material>();
    m_Material->CreateRequired(material);
}

void CautionTape::SetSpan(const Vector3& start, const Vector3& end, float slack)
{
    const float distance = (end - start).Length();
    ResetParticles(start, end, distance * (std::max)(slack, 1.0f), true);
}

void CautionTape::SetHanging(const Vector3& anchor, float length, const Vector3& direction)
{
    Vector3 along = direction;
    if (along.LengthSquared() <= 0.0f)
    {
        along = Vector3(0.0f, -1.0f, 0.0f);
    }
    along.Normalize();
    ResetParticles(anchor, anchor + along * length, length, false);
}

void CautionTape::AddPost(const Vector3& base, float radius, float height)
{
    m_Posts.push_back(Post{ base, radius, height });
}

// 点を、start から end へ向かう線の上に並べている。両端を結ぶときは、帯が長い分だけ放物線で下へたるませておく
void CautionTape::ResetParticles(const Vector3& start, const Vector3& end, float length, bool pinEnd)
{
    m_Length = length;
    const float segmentLength = length / static_cast<float>(Segments);
    const float span = (end - start).Length();
    // 帯の長さと2点の距離の差から、たるみの深さをおおまかに決めている（放物線の弧の長さの近似）
    const float sag = pinEnd && length > span ? std::sqrt(3.0f * span * (length - span) / 8.0f) : 0.0f;
    // 帯の幅の向き：両端を結ぶときは縦（柱に巻いたテープのように）、垂れるときは垂れる向きと上の両方に直交する横向き
    Vector3 widthAxis(0.0f, 1.0f, 0.0f);
    if (!pinEnd)
    {
        Vector3 side = (end - start).Cross(Vector3(0.0f, 1.0f, 0.0f));
        if (side.LengthSquared() > 0.0f)
        {
            side.Normalize();
            widthAxis = side;
        }
    }
    for (int column = 0; column < Columns; ++column)
    {
        const float t = static_cast<float>(column) / static_cast<float>(Segments);
        Vector3 center = Vector3::Lerp(start, end, t);
        center.y -= sag * 4.0f * t * (1.0f - t);
        for (int row = 0; row < 2; ++row)
        {
            Particle& particle = m_Particles[static_cast<std::size_t>(IndexOf(column, row))];
            particle.Position = center + widthAxis * (row == 0 ? TapeWidth * 0.5f : -TapeWidth * 0.5f);
            particle.Previous = particle.Position;
            const bool pinned = column == 0 || (pinEnd && column == Segments);
            particle.InverseMass = pinned ? 0.0f : 1.0f;
        }
    }
    BuildConstraints(segmentLength);
    m_StepRemainder = 0.0f;
    m_Ready = true;
    RebuildMesh();
}

void CautionTape::BuildConstraints(float segmentLength)
{
    m_Constraints.clear();
    const auto add = [this](int a, int b, float stiffness)
    {
        const float rest = (m_Particles[static_cast<std::size_t>(a)].Position - m_Particles[static_cast<std::size_t>(b)].Position).Length();
        m_Constraints.push_back(Constraint{ static_cast<std::uint16_t>(a), static_cast<std::uint16_t>(b), rest, stiffness });
    };
    const float diagonal = std::sqrt(segmentLength * segmentLength + TapeWidth * TapeWidth);
    for (int column = 0; column < Columns; ++column)
    {
        // 横（幅）
        add(IndexOf(column, 0), IndexOf(column, 1), StretchStiffness);
        if (column + 1 < Columns)
        {
            // 縦（長さの向き）は、並べた位置ではなく決まった区切りの長さを保たせる（たるませた分の長さを持たせるため）
            for (int row = 0; row < 2; ++row)
            {
                m_Constraints.push_back(Constraint{ static_cast<std::uint16_t>(IndexOf(column, row)),
                    static_cast<std::uint16_t>(IndexOf(column + 1, row)), segmentLength, StretchStiffness });
            }
            // 斜め
            m_Constraints.push_back(Constraint{ static_cast<std::uint16_t>(IndexOf(column, 0)),
                static_cast<std::uint16_t>(IndexOf(column + 1, 1)), diagonal, ShearStiffness });
            m_Constraints.push_back(Constraint{ static_cast<std::uint16_t>(IndexOf(column, 1)),
                static_cast<std::uint16_t>(IndexOf(column + 1, 0)), diagonal, ShearStiffness });
        }
        // 曲げ（1つ飛ばし）
        if (column + 2 < Columns)
        {
            for (int row = 0; row < 2; ++row)
            {
                m_Constraints.push_back(Constraint{ static_cast<std::uint16_t>(IndexOf(column, row)),
                    static_cast<std::uint16_t>(IndexOf(column + 2, row)), segmentLength * 2.0f, BendStiffness });
            }
        }
    }
}

void CautionTape::Update()
{
    if (!m_Ready)
    {
        return;
    }
    const float deltaTime = Application::GetDeltaTime();
    // プレイヤーの体を、このフレームだけの柱として扱う（名前で探す。森とタイトルの後ろの森の両方にいる）
    m_HasBody = false;
    if (const Player* player = Core::Game::GetInstance()->GetObj<Player>("Player"))
    {
        m_Body = Post{ player->GetPosition(), PlayerBodyRadius, PlayerBodyHeight };
        m_HasBody = true;
    }
    m_StepRemainder += deltaTime;
    int steps = 0;
    while (m_StepRemainder >= StepSeconds && steps < MaxStepsPerFrame)
    {
        Step(StepSeconds);
        m_StepRemainder -= StepSeconds;
        ++steps;
    }
    // 追いつけなかった分は捨てる（遅れを次のフレームへ持ち越すと、どんどん遅れていくため）
    if (steps == MaxStepsPerFrame)
    {
        m_StepRemainder = 0.0f;
    }
    RebuildMesh();
}

void CautionTape::Step(float stepSeconds)
{
    m_Time += stepSeconds;
    ++m_StepCount;
    ApplyForces(stepSeconds);
    // Verlet 積分：前の位置との差を速さとして、加速度の分だけ進める
    const float stepSquared = stepSeconds * stepSeconds;
    for (std::size_t i = 0; i < m_Particles.size(); ++i)
    {
        Particle& particle = m_Particles[i];
        if (particle.InverseMass <= 0.0f)
        {
            continue;
        }
        const Vector3 velocity = (particle.Position - particle.Previous) * VelocityDamping;
        particle.Previous = particle.Position;
        particle.Position += velocity + m_Acceleration[i] * stepSquared;
    }
    for (int iteration = 0; iteration < SolverIterations; ++iteration)
    {
        SolveConstraints();
    }
    SolveCollisions();
}

// 重力・風・雨粒の力を、点ごとの加速度にまとめている
void CautionTape::ApplyForces(float stepSeconds)
{
    std::fill(m_Acceleration.begin(), m_Acceleration.end(), Vector3(0.0f, -Gravity, 0.0f));
    // 風：三角形ごとに、面の向きへの相対速度の分だけ押す（角の3点へ等分する）
    const auto pushTriangle = [this, stepSeconds](int a, int b, int c)
    {
        const Particle& pa = m_Particles[static_cast<std::size_t>(a)];
        const Particle& pb = m_Particles[static_cast<std::size_t>(b)];
        const Particle& pc = m_Particles[static_cast<std::size_t>(c)];
        Vector3 normal = (pb.Position - pa.Position).Cross(pc.Position - pa.Position);
        if (normal.LengthSquared() <= 0.0f)
        {
            return;
        }
        normal.Normalize();
        const Vector3 center = (pa.Position + pb.Position + pc.Position) / 3.0f;
        const Vector3 velocity = ((pa.Position - pa.Previous) + (pb.Position - pb.Previous) + (pc.Position - pc.Previous)) / (3.0f * stepSeconds);
        const Vector3 relative = WindAt(center) - velocity;
        const float normalSpeed = normal.Dot(relative);
        const Vector3 push = (normal * (normalSpeed * AeroStrength) + (relative - normal * normalSpeed) * SkinFriction) / 3.0f;
        m_Acceleration[static_cast<std::size_t>(a)] += push;
        m_Acceleration[static_cast<std::size_t>(b)] += push;
        m_Acceleration[static_cast<std::size_t>(c)] += push;
    };
    for (int column = 0; column < Segments; ++column)
    {
        pushTriangle(IndexOf(column, 0), IndexOf(column + 1, 0), IndexOf(column, 1));
        pushTriangle(IndexOf(column + 1, 0), IndexOf(column + 1, 1), IndexOf(column, 1));
    }
    // 雨粒：決まった間隔で、番号から選んだ1点を下へはじく
    if (m_StepCount % RaindropInterval == 0)
    {
        const std::uint32_t pick = static_cast<std::uint32_t>(HashUnit(m_StepCount + static_cast<std::uint32_t>(m_WindPhase * 1000.0f)) * ParticleCount);
        Particle& particle = m_Particles[(std::min)(static_cast<std::size_t>(pick), m_Particles.size() - 1)];
        if (particle.InverseMass > 0.0f)
        {
            // 前の位置を上へずらすと、次の刻みで下向きの速さになる
            particle.Previous.y += RaindropKick * stepSeconds;
        }
    }
}

DirectX::SimpleMath::Vector3 CautionTape::WindAt(const Vector3& position) const
{
    const float time = m_Time + m_WindPhase;
    // ゆっくりした突風（0〜1）：2つの波を掛け合わせて、強い時間と凪の時間を作っている
    const float gust = 0.5f + 0.5f * std::sin(time * GustSlowRate) * (0.6f + 0.4f * std::sin(time * GustFastRate + 1.3f));
    // 場所と時間で変わる細かい乱れ（帯の先と元で違う向きに吹く）
    const float phaseX = position.x * TurbulenceSpaceRate + time * TurbulenceTimeRate;
    const float phaseZ = position.z * TurbulenceSpaceRate - time * TurbulenceTimeRate * 0.8f;
    const Vector3 turbulence(std::sin(phaseZ + 0.7f), 0.6f * std::sin(phaseX * 1.3f + phaseZ), std::cos(phaseX));
    return WindDirection * (WindBaseSpeed + WindGustSpeed * gust * gust) + turbulence * WindTurbulenceSpeed;
}

void CautionTape::SolveConstraints()
{
    for (const Constraint& constraint : m_Constraints)
    {
        Particle& a = m_Particles[constraint.A];
        Particle& b = m_Particles[constraint.B];
        const float weight = a.InverseMass + b.InverseMass;
        if (weight <= 0.0f)
        {
            continue;
        }
        const Vector3 delta = b.Position - a.Position;
        const float length = delta.Length();
        if (length <= 0.0f)
        {
            continue;
        }
        // 長すぎる分（短すぎる分）を、重さの逆数の割合で2点に分けて戻している
        const Vector3 correction = delta * ((length - constraint.RestLength) / length * constraint.Stiffness / weight);
        a.Position += correction * a.InverseMass;
        b.Position -= correction * b.InverseMass;
    }
}

// 地面と柱から点を押し出し、触れている間は横に滑りにくくしている（前の位置を今の位置へ寄せると、速さが減る）
void CautionTape::SolveCollisions()
{
    for (Particle& particle : m_Particles)
    {
        if (particle.InverseMass <= 0.0f)
        {
            continue;
        }
        const float floor = m_GroundY + SurfaceClearance;
        if (particle.Position.y < floor)
        {
            particle.Position.y = floor;
            particle.Previous.x += (particle.Position.x - particle.Previous.x) * (1.0f - ContactFriction);
            particle.Previous.z += (particle.Position.z - particle.Previous.z) * (1.0f - ContactFriction);
        }
        for (std::size_t postIndex = 0; postIndex < m_Posts.size() + (m_HasBody ? 1u : 0u); ++postIndex)
        {
            const Post& post = postIndex < m_Posts.size() ? m_Posts[postIndex] : m_Body;
            if (particle.Position.y < post.Base.y || particle.Position.y > post.Base.y + post.Height)
            {
                continue;
            }
            Vector2 fromAxis(particle.Position.x - post.Base.x, particle.Position.z - post.Base.z);
            const float distance = fromAxis.Length();
            const float surface = post.Radius + SurfaceClearance;
            if (distance >= surface || distance <= 0.0f)
            {
                continue;
            }
            fromAxis *= surface / distance;
            particle.Position.x = post.Base.x + fromAxis.x;
            particle.Position.z = post.Base.z + fromAxis.y;
            particle.Previous += (particle.Position - particle.Previous) * (1.0f - ContactFriction);
        }
    }
}

// 点の位置から、表と裏の頂点（位置・法線・画像の座標）を作り直して、GPUへ送っている
void CautionTape::RebuildMesh()
{
    const std::size_t back = static_cast<std::size_t>(ParticleCount);
    const float segmentLength = m_Length / static_cast<float>(Segments);
    for (int column = 0; column < Columns; ++column)
    {
        const int previous = (std::max)(column - 1, 0);
        const int next = (std::min)(column + 1, Segments);
        const Vector3 along =
            (m_Particles[static_cast<std::size_t>(IndexOf(next, 0))].Position + m_Particles[static_cast<std::size_t>(IndexOf(next, 1))].Position) -
            (m_Particles[static_cast<std::size_t>(IndexOf(previous, 0))].Position + m_Particles[static_cast<std::size_t>(IndexOf(previous, 1))].Position);
        const Vector3 across = m_Particles[static_cast<std::size_t>(IndexOf(column, 1))].Position - m_Particles[static_cast<std::size_t>(IndexOf(column, 0))].Position;
        Vector3 normal = along.Cross(across);
        if (normal.LengthSquared() > 0.0f)
        {
            normal.Normalize();
        }
        for (int row = 0; row < 2; ++row)
        {
            const std::size_t index = static_cast<std::size_t>(IndexOf(column, row));
            VERTEX_3D& front = m_Vertices[index];
            front.position = m_Particles[index].Position;
            front.normal = normal;
            front.color = Color(1.0f, 1.0f, 1.0f, 1.0f);
            front.uv = Vector2(static_cast<float>(column) * segmentLength / TextureRepeatLength, static_cast<float>(row));
            VERTEX_3D& reverse = m_Vertices[index + back];
            reverse = front;
            reverse.normal = -normal;
        }
    }
    // 描画と影の省略の判定（視錐台・光の届く範囲）は、位置と大きさから作る境界の球を使うので、
    // 点を囲む箱の中心と大きさを入れている（頂点はワールド座標のまま描くので、描画の行列には使わない）
    Vector3 lowest = m_Particles.front().Position;
    Vector3 highest = lowest;
    for (const Particle& particle : m_Particles)
    {
        lowest = Vector3::Min(lowest, particle.Position);
        highest = Vector3::Max(highest, particle.Position);
    }
    m_Position = (lowest + highest) * 0.5f;
    m_Scale = highest - lowest + Vector3(TapeWidth, TapeWidth, TapeWidth);
    if (!m_VertexBuffer.Modify(m_Vertices))
    {
        m_Ready = false;
    }
}

void CautionTape::BindGeometry()
{
    Matrix world = Matrix::Identity;
    Renderer::SetWorldMatrix(&world);
    ID3D11DeviceContext* context = Renderer::GetDeviceContext();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_VertexBuffer.SetGPU();
    m_IndexBuffer.SetGPU();
}

void CautionTape::Draw(Camera* camera)
{
    if (!m_Ready)
    {
        return;
    }
    camera->SetCamera();
    BindGeometry();
    m_Shader.SetGPU();
    m_Material->SetGPU();
    m_Texture.SetGPU();
    Renderer::GetDeviceContext()->DrawIndexed(static_cast<UINT>(m_Indices.size()), 0, 0);
}

void CautionTape::DrawShadow()
{
    if (!m_Ready)
    {
        return;
    }
    BindGeometry();
    Core::Game::GetInstance()->GetShadowMap()->SetShader();
    Renderer::GetDeviceContext()->DrawIndexed(static_cast<UINT>(m_Indices.size()), 0, 0);
}

void CautionTape::Uninit()
{
    m_Ready = false;
    m_Particles.clear();
    m_Constraints.clear();
    m_Posts.clear();
}
