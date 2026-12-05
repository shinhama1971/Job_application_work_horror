// ============================================================================
// ファイルの役割: 反射のレイトレーシング（DirectX 11 のソフトウェアのレイトレ）。
//   場面の壁・天井の照明・扉の三角形を集めて BVH（三角形を箱で入れ子に分けた木）を作り、
//   床・水たまり・鏡のピクセルシェーダーが、反射の光線を本物の三角形に当てられるようにしている（shader/rayTracingBvh.hlsli）。
// 主な技術: SAH（表面積で分け方の良さを測る）の12区切りのビニングによる BVH の構築、
//           ノードを配列に平らに並べる（右の子 = 左の子 + 1）、別のスレッドでの構築、StructuredBuffer
//
// ・DirectX 12 の DXR なら GPU のレイトレの回路が BVH を作って光線を当てるが、DirectX 11 にはない。
//   そこで BVH を CPU で作り、光線をたどる処理をシェーダーで自分で書いている（DXR の BLAS と光線の判定を手で作るのと同じ）。
// ・BVH は DXR と同じ2段にしている。
//   1段目：止まっている物（場面の大部分）をワールド座標の1つの大きな BVH にまとめる。形（位置）が変わったときだけ、
//          別のスレッドで作り直す。作り終わるまでは前の BVH を使う（ゲームは止まらない）。
//   2段目：動いた物（揺れる照明・開いている途中の扉）は、物の形ごとの BLAS（物の座標の BVH。同じ形の物は使い回す）を作っておき、
//          毎フレーム、物の置き方（ワールドから物の座標への行列）と、物の箱の木（TLAS）だけを作り直して送る。
//          シェーダーは光線を物の座標へ変えてから BLAS をたどるので、動く物も毎フレームその位置で映る。
//   動いた物の古い位置の三角形が1段目に残っている間は、材質の印でその三角形を隠し、二重に映らないようにしている。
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

        // GPU へ送る2段目の物（RtInstance と同じ並び。64バイト）。ワールドから物の座標への行列（3行。各行の w は平行移動）、
        // BLAS の根のノードの番号、材質の番号の始まり（物の番号 × 2。三角形の部位 0・1 を足して使う）
        struct GpuInstance
        {
            float WorldToObject[3][4];
            uint32_t BlasRoot;
            uint32_t SurfaceBase;
            uint32_t Padding[2];
        };
        static_assert(sizeof(GpuInstance) == 64);

        void Init();
        void Uninit();

        // 毎フレーム、本描画の前に呼ぶ。形が変わっていれば別のスレッドで BVH を作り直し、できた BVH と今の色を GPU へ送り、
        // ピクセルシェーダーの t20〜t22 に設定している。enabled が false なら外して、シェーダーは部屋の形の反射に戻る
        void Update(const std::vector<std::unique_ptr<Object>>& objects, bool enabled);
        // 場面を切り替えたとき（前の場面の物を消した後）に呼ぶ。前の場面の BVH を外し、物の記録を捨てている。
        // 前の場面の BVH を作っている途中なら、終わるのを待たずに捨てる（できても使わない）。
        // 呼ばないと、タイトルの後ろの森の BVH が1面の最初に映り、前の場面の物と同じ住所に作られた物を「動いた物」と取り違える
        void Invalidate();

        // デバッグ画面に出す値：三角形の数・ノードの数・最後に作るのにかかった時間（ミリ秒）・作り直した回数・
        // このフレームの2段目の物の数
        uint32_t GetTriangleCount() const { return m_TriangleCount; }
        uint32_t GetNodeCount() const { return m_NodeCount; }
        float GetLastBuildMilliseconds() const { return m_LastBuildMilliseconds; }
        uint32_t GetBuildCount() const { return m_BuildCount; }
        uint32_t GetDynamicInstanceCount() const { return m_DynamicInstanceCount; }

    private:
        // 木（ノードと、葉の順に並べた三角形）
        struct Tree
        {
            std::vector<GpuNode> Nodes;
            std::vector<GpuTriangle> Triangles;
        };
        // 別のスレッドで作った結果
        struct BuildResult
        {
            Tree Bvh;
            // 材質の番号を決めたときの物の並びと、そのときの置き方・形の見分けの値（今の物と比べて、1段目の写しが古いかを見分ける）
            std::vector<const Object*> Instances;
            std::vector<DirectX::SimpleMath::Matrix> Worlds;
            std::vector<uint64_t> Identities;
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

        // 2段目の物（このフレーム）：材質を送る物、置き方、BLAS の根、物の座標の箱
        struct DynamicInstance
        {
            const Object::RayTracingInstance* Source;
            DirectX::SimpleMath::Matrix World;
            uint32_t BlasRoot;
            DirectX::SimpleMath::Vector3 LocalMin;
            DirectX::SimpleMath::Vector3 LocalMax;
        };
        // 形ごとの BLAS（ノードの始まりと、物の座標の箱）
        struct BlasEntry
        {
            uint32_t Root;
            DirectX::SimpleMath::Vector3 LocalMin;
            DirectX::SimpleMath::Vector3 LocalMax;
        };

        // 物の三角形を、matrix で変えた座標で作っている（1段目はワールド行列、BLAS は単位行列で物の座標のまま）
        static std::shared_ptr<const std::vector<SourceTriangle>> MakeTriangles(const Object::RayTracingInstance& instance,
            const DirectX::SimpleMath::Matrix& matrix);
        // 形の中身（頂点の位置と色・インデックス・部位の分かれ目）から求めた値。同じ形の物は同じ BLAS を使う。
        // 中身を全部読むので、2段目に入れる物の分だけ求めている
        static uint64_t HashShape(const Object::RayTracingInstance& instance);
        // 三角形から SAH の木を作っている（1段目と BLAS で共通）
        static Tree BuildTree(std::vector<SourceTriangle> triangles);
        static BuildResult Build(std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces,
            std::vector<const Object*> instances, std::vector<DirectX::SimpleMath::Matrix> worlds,
            std::vector<uint64_t> identities);
        void Upload(BuildResult&& result);
        // 形の BLAS を探し、なければ作って溜めている（溜めすぎたら全部捨てて作り直す）。作れない形なら nullptr
        const BlasEntry* FindOrBuildBlas(uint64_t shape, const Object::RayTracingInstance& instance);
        // このフレームの2段目の物から TLAS と置き方を作り、BLAS と一緒に GPU へ送っている
        void UploadDynamic(std::vector<DynamicInstance>& dynamics, uint32_t surfaceBase);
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
        // 形の見分けの値（頂点の配列の場所と数。安く求まる）、形の中身の値（BLAS を探すときだけ求める。0 はまだ）、
        // 一度でも動いたか（場面を読み込んだときに置いたまま動かない物は、2段目に入れない）
        struct ObjectState
        {
            DirectX::SimpleMath::Matrix World;
            uint32_t StillFrames = 0;
            uint64_t LastSeenFrame = 0;
            uint32_t IndexCount = 0;
            uint32_t PartSplit = 0;
            const void* VertexData = nullptr;
            std::size_t VertexCount = 0;
            uint64_t Identity = 0;
            uint64_t Shape = 0;
            bool HasMoved = false;
            std::shared_ptr<const std::vector<SourceTriangle>> Triangles;
        };
        // これだけ続けて止まった物を BVH に入れる（0.5秒。開け終わった扉は少し遅れて映る）
        static constexpr uint32_t SettleFrames = 30;
        // 場面から消えた物の記録を捨てる間隔（フレーム）
        static constexpr uint64_t CleanupFrames = 120;
        std::unordered_map<const Object*, ObjectState> m_Objects;
        uint64_t m_FrameIndex = 0;

        // 今 GPU にある BVH を作ったときの物の並びと、そのときの置き方・形、物から番号を引く表
        std::vector<const Object*> m_BuiltInstances;
        std::vector<DirectX::SimpleMath::Matrix> m_BuiltWorlds;
        std::vector<uint64_t> m_BuiltIdentities;
        std::unordered_map<const Object*, uint32_t> m_InstanceSlots;

        // 2段目：形ごとの BLAS を溜めた配列（ノードと三角形。物の座標）と GPU のバッファ、毎フレームの置き方と TLAS のバッファ
        std::unordered_map<uint64_t, BlasEntry> m_BlasEntries;
        Tree m_BlasPool;
        bool m_BlasPoolDirty = false;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_BlasNodeBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_BlasNodeView;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_BlasTriangleBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_BlasTriangleView;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_InstanceBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_InstanceView;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_TlasNodeBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_TlasNodeView;
        uint32_t m_DynamicInstanceCount = 0;
        // 作り直しの途中の結果と、形の変化を見分けるための値（今の BVH の値・作っている途中の値）
        std::future<BuildResult> m_PendingBuild;
        uint64_t m_BuiltSignature = 0;
        uint64_t m_PendingSignature = 0;
        // 場面を切り替えて捨てた、作っている途中の BVH（std::async の future は、捨てると終わるまで待つので、終わるまでここに置く）
        std::vector<std::future<BuildResult>> m_DiscardedBuilds;

        uint32_t m_TriangleCount = 0;
        uint32_t m_NodeCount = 0;
        float m_LastBuildMilliseconds = 0.0f;
        uint32_t m_BuildCount = 0;
    };
}
