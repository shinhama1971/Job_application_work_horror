// ============================================================================
// ファイルの役割: 反射のレイトレーシング（DirectX 11 のソフトウェアのレイトレ）。
//   場面の壁・天井の照明・扉の三角形を集めて BVH（三角形を箱で入れ子に分けた木）を作り、
//   床・水たまり・鏡のピクセルシェーダーが、反射の光線を本物の三角形に当てられるようにしている（shader/rayTracingBvh.hlsli）。
// 主な技術: SAH（表面積で分け方の良さを測る）の12区切りのビニングによる BVH の構築、
//           ノードを配列に平らに並べる（右の子 = 左の子 + 1）、別のスレッドでの構築、StructuredBuffer
//
// ・DirectX 12 の DXR なら GPU のレイトレの回路が BVH を作って光線を当てるが、DirectX 11 にはない。
//   そこで BVH を CPU で作り、光線をたどる処理をシェーダーで自分で書いている（DXR の BLAS と光線の判定を手で作るのと同じ）。
// ・形（位置）が変わった（扉が開いた・壁が消えた）ときだけ、別のスレッドで作り直す。作り終わるまでは前の BVH を使う
//   （数フレーム遅れて映るが、ゲームは止まらない）。
// ・色と光る強さは毎フレーム送り直す（照明のちらつきや停電は、作り直さずにすぐ映る）。
// ============================================================================

#pragma once
#include "shader/renderingConfig.hlsli"
#include "Object.h"

#include <cstdint>
#include <future>
#include <memory>
#include <unordered_map>
#include <vector>

#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

namespace Effect
{
    class RayTracingScene
    {
    public:
        // GPU へ送るノード（rayTracingBvh.hlsli の RtNode と同じ並び。32バイト）。
        // Count が 0 なら内側のノードで LeftOrFirst は左の子の番号（右の子はその次）、1以上なら葉で LeftOrFirst は最初の三角形の番号
        struct GpuNode
        {
            float BoundsMin[3];
            uint32_t LeftOrFirst;
            float BoundsMax[3];
            uint32_t Count;
        };
        static_assert(sizeof(GpuNode) == 32);

        // GPU へ送る三角形（RtTriangle と同じ並び。48バイト）。1つ目の頂点と2辺（Möller–Trumbore の交差判定にそのまま使う形）、
        // 材質の番号（物ごと・部位ごと）と、頂点の色（RGBA 8ビットずつ）
        struct GpuTriangle
        {
            float V0[3];
            uint32_t Surface;
            float Edge1[3];
            uint32_t PackedColor;
            float Edge2[3];
            uint32_t Padding;
        };
        static_assert(sizeof(GpuTriangle) == 48);

        void Init();
        void Uninit();

        // 毎フレーム、本描画の前に呼ぶ。形が変わっていれば別のスレッドで BVH を作り直し、できた BVH と今の色を GPU へ送り、
        // ピクセルシェーダーの t20〜t22 に設定している。enabled が false なら外して、シェーダーは部屋の形の反射に戻る
        void Update(const std::vector<std::unique_ptr<Object>>& objects, bool enabled);

        // デバッグ画面に出す値：三角形の数・ノードの数・最後に作るのにかかった時間（ミリ秒）・作り直した回数
        uint32_t GetTriangleCount() const { return m_TriangleCount; }
        uint32_t GetNodeCount() const { return m_NodeCount; }
        float GetLastBuildMilliseconds() const { return m_LastBuildMilliseconds; }
        uint32_t GetBuildCount() const { return m_BuildCount; }

    private:
        // 別のスレッドで作った結果
        struct BuildResult
        {
            std::vector<GpuNode> Nodes;
            std::vector<GpuTriangle> Triangles;
            // 材質の番号を決めたときの物の並び（同じ並びで、毎フレームの色を送る）
            std::vector<const Object*> Instances;
            float Milliseconds = 0.0f;
        };
        // 構築に使う三角形（ワールド座標）
        struct SourceTriangle
        {
            DirectX::SimpleMath::Vector3 P0;
            DirectX::SimpleMath::Vector3 P1;
            DirectX::SimpleMath::Vector3 P2;
            uint32_t Surface;
            uint32_t PackedColor;
        };

        static std::shared_ptr<const std::vector<SourceTriangle>> MakeWorldTriangles(const Object::RayTracingInstance& instance);
        static BuildResult Build(std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces,
            std::vector<const Object*> instances);
        void Upload(BuildResult&& result);
        void UploadSurfaces(const std::vector<std::unique_ptr<Object>>& objects);
        void Bind(bool enabled);

        Microsoft::WRL::ComPtr<ID3D11Buffer> m_NodeBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_NodeView;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_TriangleBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_TriangleView;
        // 材質：物ごとに2部位 × (色、光る色) の float4。毎フレーム書き換える
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_SurfaceBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_SurfaceView;
        uint32_t m_SurfaceCapacity = 0;

        // 物ごとの記録：最後に見たワールド行列・続けて止まっているフレーム数・最後に見たフレームと、
        // 止まっている物のワールド座標の三角形（形が変わったときだけ作り直す）
        struct ObjectState
        {
            DirectX::SimpleMath::Matrix World;
            uint32_t StillFrames = 0;
            uint64_t LastSeenFrame = 0;
            uint32_t IndexCount = 0;
            uint32_t PartSplit = 0;
            const void* VertexData = nullptr;
            std::size_t VertexCount = 0;
            std::shared_ptr<const std::vector<SourceTriangle>> Triangles;
        };
        // これだけ続けて止まった物を BVH に入れる（0.5秒。開け終わった扉は少し遅れて映る）
        static constexpr uint32_t SettleFrames = 30;
        // 場面から消えた物の記録を捨てる間隔（フレーム）
        static constexpr uint64_t CleanupFrames = 120;
        std::unordered_map<const Object*, ObjectState> m_Objects;
        uint64_t m_FrameIndex = 0;

        // 今 GPU にある BVH を作ったときの物の並びと、物から番号を引く表
        std::vector<const Object*> m_BuiltInstances;
        std::unordered_map<const Object*, uint32_t> m_InstanceSlots;
        // 作り直しの途中の結果と、形の変化を見分けるための値（今の BVH の値・作っている途中の値）
        std::future<BuildResult> m_PendingBuild;
        uint64_t m_BuiltSignature = 0;
        uint64_t m_PendingSignature = 0;

        uint32_t m_TriangleCount = 0;
        uint32_t m_NodeCount = 0;
        float m_LastBuildMilliseconds = 0.0f;
        uint32_t m_BuildCount = 0;
    };
}
