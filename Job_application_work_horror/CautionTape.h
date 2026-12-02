// ============================================================================
// ファイルの役割: 研究所の前の「立入禁止」の黄色いテープ。雨と風の中ではためく、布の帯を計算して描いている。
// 主な技術: 位置ベースの布の計算（Verlet 積分と、距離の拘束をくり返し満たす方法）、
//           ばね（縦・横・斜め・曲げの4種類の拘束）、風を受ける力（三角形の向きと風の向きの内積）、
//           柱とプレイヤーの体（円柱）・地面への衝突と摩擦、毎フレーム書き換える頂点バッファ、両面のメッシュ、影への描画
//
// ・帯は、長さの向きに Segments 個、幅の向きに2列の点でできている。点は1つ前の位置を覚え、
//   「今の位置 − 前の位置」を速さとして使う（Verlet 積分）。速さを持たないので、拘束で位置を直しても破綻しにくい。
// ・点どうしは、決まった長さを保とうとする拘束でつないでいる。
//     縦（長さの向き）・横（幅）… 帯が伸びない
//     斜め                      … 帯がひし形につぶれない
//     1つ飛ばし（曲げ）          … 折れ曲がりにくさ（弱くして、柔らかいテープにしている）
// ・風は、三角形ごとに「風と帯の相対速度」を面の向きへ写した分だけ押す。面が風に正対すると強く押され、
//   沿うと押されないので、帯がねじれながらはためく。風の強さは、ゆっくりした突風と細かい乱れを重ねている。
// ・雨粒が当たったように、決まった間隔で点を少し下へはじく（乱数は番号から作るので、撮影では毎回同じ動きになる）。
// ・両端を柱に結んだ帯（SetSpan）と、片側だけ結ばれてちぎれた帯（SetHanging）を作れる。
//   ちぎれた帯は、突風で柱に巻き付く（柱は円柱として、点を外へ押し出し、表面で滑りにくくしている）。
// ・計算は 1/120 秒の固定の刻みで進め、フレームの長さに左右されないようにしている。
// ・懐中電灯の影にも描くので、テープの影が濡れた地面に落ちる。
// ============================================================================

#pragma once

#include "IndexBuffer.h"
#include "Material.h"
#include "Object.h"
#include "VertexBuffer.h"

#include <SimpleMath.h>

#include <cstdint>
#include <memory>
#include <vector>

class CautionTape final : public Object
{
public:
    // 長さの向きの区切りの数（点は Segments + 1 列 × 幅の2列）
    static constexpr int Segments = 48;

    void Init() override;
    void Update() override;
    void Draw(Camera* camera) override;
    void DrawShadow() override;
    void Uninit() override;

    // 懐中電灯の影に描く。監視カメラなどの別の視点には描かない
    bool CastsShadow() const override { return true; }
    bool DrawsInAuxiliaryView() const override { return false; }

    // 両端を start と end に結んだ帯にする。slack は、2点の間の距離に対する帯の長さの割合（1より大きいほどたるむ）
    void SetSpan(const DirectX::SimpleMath::Vector3& start, const DirectX::SimpleMath::Vector3& end, float slack);
    // anchor だけに結ばれ、direction の向きへ length の長さで垂れる、ちぎれた帯にする
    void SetHanging(const DirectX::SimpleMath::Vector3& anchor, float length, const DirectX::SimpleMath::Vector3& direction);
    // ぶつかる柱（足元の中心・半径・高さ）を足す
    void AddPost(const DirectX::SimpleMath::Vector3& base, float radius, float height);
    // 地面の高さ（これより下へは行かない）
    void SetGroundHeight(float groundY) { m_GroundY = groundY; }
    // 風の揺らぎの始まりをずらす（2本のテープが同じ動きにならないように）
    void SetWindPhase(float phase) { m_WindPhase = phase; }

private:
    // 点1つ分：今の位置・1つ前の位置・重さの逆数（0なら結ばれていて動かない）
    struct Particle
    {
        DirectX::SimpleMath::Vector3 Position;
        DirectX::SimpleMath::Vector3 Previous;
        float InverseMass = 1.0f;
    };
    // 2点の間の長さを保つ拘束（硬さ 1 で完全に保つ）
    struct Constraint
    {
        std::uint16_t A = 0;
        std::uint16_t B = 0;
        float RestLength = 0.0f;
        float Stiffness = 1.0f;
    };
    // 縦に立つ柱（円柱）
    struct Post
    {
        DirectX::SimpleMath::Vector3 Base;
        float Radius = 0.0f;
        float Height = 0.0f;
    };

    static constexpr int Columns = Segments + 1;
    static constexpr int ParticleCount = Columns * 2;

    static int IndexOf(int column, int row) { return column * 2 + row; }

    // 点を並べ直し、拘束を作り直している（start から along の向きへ length の長さ。end を渡すとそこへ弧を描いてたるませる）
    void ResetParticles(const DirectX::SimpleMath::Vector3& start, const DirectX::SimpleMath::Vector3& end, float length, bool pinEnd);
    void BuildConstraints(float segmentLength);
    // 1刻み分の計算（力 → Verlet → 拘束 → 衝突）
    void Step(float stepSeconds);
    void ApplyForces(float stepSeconds);
    void SolveConstraints();
    void SolveCollisions();
    // その場所・その時刻の風（速さのベクトル）
    DirectX::SimpleMath::Vector3 WindAt(const DirectX::SimpleMath::Vector3& position) const;
    // 点の位置から、表と裏の頂点を作り直している
    void RebuildMesh();
    void BindGeometry();

    std::vector<Particle> m_Particles;
    std::vector<Constraint> m_Constraints;
    std::vector<Post> m_Posts;
    // プレイヤーの体（このフレームの位置。いないときは m_HasBody が false）
    Post m_Body;
    bool m_HasBody = false;
    std::vector<DirectX::SimpleMath::Vector3> m_Acceleration;
    float m_GroundY = -100.0f;
    float m_Length = 0.0f;
    float m_Time = 0.0f;
    float m_StepRemainder = 0.0f;
    float m_WindPhase = 0.0f;
    std::uint32_t m_StepCount = 0;
    bool m_Ready = false;

    std::vector<VERTEX_3D> m_Vertices;
    std::vector<unsigned int> m_Indices;
    VertexBuffer<VERTEX_3D> m_VertexBuffer;
    IndexBuffer m_IndexBuffer;
    std::unique_ptr<Material> m_Material;
};
