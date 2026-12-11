// ============================================================================
// ファイルの役割: 反射のレイトレーシングに使う2段の BVH を作り、GPU へ送っている（RayTracingScene.h に全体の説明）。
// ============================================================================

#include "RayTracingScene.h"

#include "Object.h"
#include "Renderer.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>

using namespace DirectX::SimpleMath;

namespace
{
    // 葉に入れる三角形の数の目安（これ以下なら分けない）。少ないほど光線の判定は速く、ノードは増える
    constexpr uint32_t LeafTriangleCount = 4;
    // SAH を調べる区切りの数（12区切りのビニング。全部の位置を調べるより速く、木の良さはほぼ変わらない）
    constexpr int SahBinCount = 12;
    // 1つの場面で入れる三角形の上限（超えた分は入れない。森の木のモデルなど、大きすぎる場面で作るのに時間がかからないように）
    constexpr uint32_t MaxTriangles = SIGNAL_LOST_RT_MAX_TRIANGLES;
    // 1つの物が持つ部位の数（光らない部位と光る部位）と、1部位の材質の float4 の数（色・光る色）
    constexpr uint32_t PartsPerInstance = 2;
    constexpr uint32_t VectorsPerSurface = 2;
    // 材質のバッファを広げるときの最小の物の数
    constexpr uint32_t MinSurfaceCapacity = 256;
    // 広い面（壁・天井）の三角形が、面と平行な箱の厚さ0で判定から漏れないよう、箱に足す厚さ
    constexpr float BoundsPadding = 1.0e-3f;
    // 光る色の w に入れる「1段目のこの物の三角形を隠す」印（動いた物の古い位置の写しを、2段目と二重に映さないため）
    constexpr float HiddenSurfaceFlag = 1.0f;

    // 2段目：1フレームに入れる物の数の上限（揺れる照明や開いている扉は、多くても十数個）と、
    // 2段目に入れる物の頂点の数の上限（大きなモデルを毎フレーム動かすと、BLAS を作るのに時間がかかるため。超えた物は止まるまで待つ）
    constexpr uint32_t MaxDynamicInstances = 64;
    constexpr std::size_t MaxDynamicVertices = 4096;
    // 溜めておく BLAS の三角形の数の上限（超えたら全部捨てて、そのフレームから作り直す）
    constexpr std::size_t MaxBlasPoolTriangles = 65536;
    // TLAS の葉に入れる物の数
    constexpr uint32_t TlasLeafInstanceCount = 2;
    // 箱の角の数
    constexpr int BoxCornerCount = 8;

    // 形の変化を見分ける値（FNV-1a の64ビット）に、値をまぜている
    constexpr uint64_t HashOffset = 1469598103934665603ull;
    constexpr uint64_t HashPrime = 1099511628211ull;
    void HashBytes(uint64_t& hash, const void* data, std::size_t size)
    {
        const auto* bytes = static_cast<const unsigned char*>(data);
        for (std::size_t index = 0; index < size; ++index)
        {
            hash ^= bytes[index];
            hash *= HashPrime;
        }
    }

    // 頂点の色（0〜1）を RGBA 8ビットずつにまとめている（シェーダーの UnpackRtColor で戻す）
    uint32_t PackColor(const Color& color)
    {
        const auto toByte = [](float value)
        {
            return static_cast<uint32_t>(std::lround((std::clamp)(value, 0.0f, 1.0f) * 255.0f));
        };
        return toByte(color.x) | (toByte(color.y) << 8) | (toByte(color.z) << 16) | (toByte(color.w) << 24);
    }

    // 箱（最小・最大の角）
    struct Bounds
    {
        Vector3 Min = Vector3((std::numeric_limits<float>::max)());
        Vector3 Max = Vector3(-(std::numeric_limits<float>::max)());
        void Grow(const Vector3& point)
        {
            Min = Vector3::Min(Min, point);
            Max = Vector3::Max(Max, point);
        }
        void Grow(const Bounds& other)
        {
            Min = Vector3::Min(Min, other.Min);
            Max = Vector3::Max(Max, other.Max);
        }
        bool IsValid() const { return Min.x <= Max.x; }
        // 表面積（光線が箱に当たる確率は表面積に比例する、というのが SAH の考え方）
        float Area() const
        {
            if (!IsValid())
            {
                return 0.0f;
            }
            const Vector3 size = Max - Min;
            return size.x * size.y + size.y * size.z + size.z * size.x;
        }
    };

    float Axis(const Vector3& vector, int axis)
    {
        return axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z;
    }

    // ノードに箱を書いている（面と平行な三角形が漏れないよう、少し厚くする）
    void WriteNodeBounds(Effect::RayTracingScene::GpuNode& node, const Bounds& bounds)
    {
        node.BoundsMin[0] = bounds.Min.x - BoundsPadding;
        node.BoundsMin[1] = bounds.Min.y - BoundsPadding;
        node.BoundsMin[2] = bounds.Min.z - BoundsPadding;
        node.BoundsMax[0] = bounds.Max.x + BoundsPadding;
        node.BoundsMax[1] = bounds.Max.y + BoundsPadding;
        node.BoundsMax[2] = bounds.Max.z + BoundsPadding;
    }

    // GPU だけが読む（IMMUTABLE）StructuredBuffer を作っている
    bool CreateImmutableBuffer(const void* data, uint32_t count, uint32_t stride,
        Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view)
    {
        buffer.Reset();
        view.Reset();
        if (count == 0)
        {
            return false;
        }
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = count * stride;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride = stride;
        D3D11_SUBRESOURCE_DATA initial{};
        initial.pSysMem = data;
        ID3D11Device* device = Renderer::GetDevice();
        if (FAILED(device->CreateBuffer(&desc, &initial, buffer.GetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(buffer.Get(), nullptr, view.GetAddressOf())))
        {
            buffer.Reset();
            view.Reset();
            return false;
        }
        return true;
    }

    // CPU が毎フレーム書き換える（DYNAMIC）StructuredBuffer を作っている
    bool CreateDynamicBuffer(uint32_t count, uint32_t stride,
        Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view)
    {
        buffer.Reset();
        view.Reset();
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = count * stride;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride = stride;
        ID3D11Device* device = Renderer::GetDevice();
        if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(buffer.Get(), nullptr, view.GetAddressOf())))
        {
            buffer.Reset();
            view.Reset();
            return false;
        }
        return true;
    }

    // DYNAMIC のバッファへ、先頭から書いている
    template <typename T>
    void WriteDynamicBuffer(ID3D11Buffer* buffer, const std::vector<T>& values)
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        if (buffer != nullptr && SUCCEEDED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            std::memcpy(mapped.pData, values.data(), values.size() * sizeof(T));
            context->Unmap(buffer, 0);
        }
    }

    // 物から受け取ったレイトレの形を、毎フレーム集めた1件（State は物ごとの記録。このフレームの間は消さない）
    template <typename State>
    struct FrameInstance
    {
        const Object* Owner;
        Object::RayTracingInstance Instance;
        State* Record;
    };
}

namespace Effect
{
    void RayTracingScene::Init()
    {
        m_BuiltSignature = 0;
        m_PendingSignature = 0;
    }

    void RayTracingScene::Uninit()
    {
        // 作っている途中なら、終わるのを待ってから捨てている（スレッドが解放後のものに触れないように）
        if (m_PendingBuild.valid())
        {
            m_PendingBuild.wait();
            m_PendingBuild = {};
        }
        for (std::future<BuildResult>& discarded : m_DiscardedBuilds)
        {
            discarded.wait();
        }
        m_DiscardedBuilds.clear();
        Bind(false);
        m_NodeView.Reset();
        m_NodeBuffer.Reset();
        m_TriangleView.Reset();
        m_TriangleBuffer.Reset();
        m_SurfaceView.Reset();
        m_SurfaceBuffer.Reset();
        m_SurfaceCapacity = 0;
        m_BlasNodeView.Reset();
        m_BlasNodeBuffer.Reset();
        m_BlasTriangleView.Reset();
        m_BlasTriangleBuffer.Reset();
        m_InstanceView.Reset();
        m_InstanceBuffer.Reset();
        m_TlasNodeView.Reset();
        m_TlasNodeBuffer.Reset();
        m_BlasEntries.clear();
        m_BlasPool = {};
        m_BuiltInstances.clear();
        m_BuiltWorlds.clear();
        m_BuiltIdentities.clear();
        m_InstanceSlots.clear();
        m_Objects.clear();
    }

    void RayTracingScene::Invalidate()
    {
        // 作っている途中の前の場面の BVH は、別の置き場へ移すだけにしている（待つと、場面の切り替えで止まるため）
        if (m_PendingBuild.valid())
        {
            m_DiscardedBuilds.push_back(std::move(m_PendingBuild));
            m_PendingBuild = {};
        }
        m_NodeView.Reset();
        m_NodeBuffer.Reset();
        m_TriangleView.Reset();
        m_TriangleBuffer.Reset();
        m_TriangleCount = 0;
        m_NodeCount = 0;
        m_BuiltSignature = 0;
        m_PendingSignature = 0;
        m_BuiltInstances.clear();
        m_BuiltWorlds.clear();
        m_BuiltIdentities.clear();
        m_InstanceSlots.clear();
        m_Objects.clear();
        m_DynamicInstanceCount = 0;
        Bind(false);
    }

    void RayTracingScene::Update(const std::vector<std::unique_ptr<Object>>& objects, bool enabled)
    {
        // 場面を切り替えて捨てた BVH のうち、作り終わった物を片付けている
        std::erase_if(m_DiscardedBuilds, [](std::future<BuildResult>& discarded)
            {
                return discarded.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
            });
        if (!enabled)
        {
            Bind(false);
            return;
        }

        // 1) 作り終わった BVH があれば、GPU へ送って入れ替えている
        if (m_PendingBuild.valid() &&
            m_PendingBuild.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            Upload(m_PendingBuild.get());
            m_BuiltSignature = m_PendingSignature;
        }

        // 2) 今の形の値を求め、今の BVH と違い、作っている途中でもなければ、別のスレッドで1段目を作り直している。
        //    揺れる照明・ガタつく扉のように動いている物は、1段目に入れない（入れると毎フレーム作り直しになるため）。
        //    動いている物は2段目（物の座標の BLAS と、毎フレームの TLAS）で映し、SettleFrames フレーム止まったら1段目に入る。
        //    物ごとのワールド座標の三角形は覚えておき、形が変わった物だけを計算し直している
        //    （全部の物を毎回計算すると、1面の約27万個で13ミリ秒かかり、作り直すたびにカクついたため）
        ++m_FrameIndex;
        std::vector<FrameInstance<ObjectState>> frames;
        frames.reserve(objects.size());
        std::vector<std::size_t> settled;
        settled.reserve(objects.size());
        uint64_t signature = HashOffset;
        for (const auto& object : objects)
        {
            Object::RayTracingInstance instance{};
            if (object->IsDestroy() || !object->GetRayTracingInstance(instance) ||
                instance.Vertices == nullptr || instance.Indices == nullptr || instance.IndexCount == 0)
            {
                continue;
            }
            const Object* owner = object.get();
            // 初めて見る物（場面を読み込んだときに置いた物）は、止まっている物として扱う
            auto [found, inserted] = m_Objects.try_emplace(owner);
            ObjectState& state = found->second;
            if (inserted)
            {
                state.World = instance.World;
                state.StillFrames = SettleFrames;
            }
            else if (std::memcmp(&state.World, &instance.World, sizeof(Matrix)) != 0)
            {
                state.World = instance.World;
                state.StillFrames = 0;
                state.HasMoved = true;
                state.Triangles.reset();
            }
            else if (state.StillFrames < SettleFrames)
            {
                ++state.StillFrames;
            }
            state.LastSeenFrame = m_FrameIndex;
            const void* vertexData = instance.Vertices->data();
            const std::size_t vertexCount = instance.Vertices->size();
            if (inserted || state.IndexCount != instance.IndexCount || state.PartSplit != instance.PartSplit ||
                state.VertexData != vertexData || state.VertexCount != vertexCount)
            {
                state.IndexCount = instance.IndexCount;
                state.PartSplit = instance.PartSplit;
                state.VertexData = vertexData;
                state.VertexCount = vertexCount;
                state.Identity = HashOffset;
                HashBytes(state.Identity, &vertexData, sizeof(vertexData));
                HashBytes(state.Identity, &vertexCount, sizeof(vertexCount));
                HashBytes(state.Identity, &instance.IndexCount, sizeof(instance.IndexCount));
                HashBytes(state.Identity, &instance.PartSplit, sizeof(instance.PartSplit));
                state.Shape = 0;
                state.Triangles.reset();
            }
            frames.push_back({ owner, instance, &state });
            if (state.StillFrames < SettleFrames)
            {
                continue;
            }
            if (state.Triangles == nullptr)
            {
                state.Triangles = MakeTriangles(instance, instance.World);
            }
            HashBytes(signature, &owner, sizeof(owner));
            HashBytes(signature, &instance.World, sizeof(instance.World));
            HashBytes(signature, &state.Identity, sizeof(state.Identity));
            settled.push_back(frames.size() - 1);
        }
        if (signature != m_BuiltSignature && !m_PendingBuild.valid())
        {
            // 別のスレッドへは、物ごとの三角形を共有で渡すだけにしている（つなぎ合わせと材質の番号付けは別のスレッドで行う）
            std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces;
            std::vector<const Object*> owners;
            std::vector<Matrix> worlds;
            std::vector<uint64_t> identities;
            pieces.reserve(settled.size());
            owners.reserve(settled.size());
            worlds.reserve(settled.size());
            identities.reserve(settled.size());
            for (const std::size_t index : settled)
            {
                const FrameInstance<ObjectState>& frame = frames[index];
                owners.push_back(frame.Owner);
                pieces.push_back(frame.Record->Triangles);
                worlds.push_back(frame.Instance.World);
                identities.push_back(frame.Record->Identity);
            }
            m_PendingSignature = signature;
            m_PendingBuild = std::async(std::launch::async, &RayTracingScene::Build, std::move(pieces), std::move(owners),
                std::move(worlds), std::move(identities));
        }

        // 3) 2段目：一度でも動いた物のうち、1段目の写しがない・古い物を集めている（1段目がまだない間は、どちらも使わない）。
        //    1段目に古い位置の写しがある物は、その三角形を隠す
        if (m_BlasPool.Triangles.size() > MaxBlasPoolTriangles)
        {
            m_BlasEntries.clear();
            m_BlasPool = {};
            m_BlasPoolDirty = true;
        }
        std::vector<DynamicInstance> dynamics;
        std::vector<uint32_t> hiddenSlots;
        if (m_NodeCount > 0)
        {
            for (FrameInstance<ObjectState>& frame : frames)
            {
                ObjectState& state = *frame.Record;
                if (!state.HasMoved || dynamics.size() >= MaxDynamicInstances || state.VertexCount > MaxDynamicVertices)
                {
                    continue;
                }
                const auto slot = m_InstanceSlots.find(frame.Owner);
                const bool upToDate = slot != m_InstanceSlots.end() &&
                    std::memcmp(&m_BuiltWorlds[slot->second], &frame.Instance.World, sizeof(Matrix)) == 0 &&
                    m_BuiltIdentities[slot->second] == state.Identity;
                if (upToDate)
                {
                    continue;
                }
                if (state.Shape == 0)
                {
                    state.Shape = HashShape(frame.Instance);
                }
                const BlasEntry* blas = FindOrBuildBlas(state.Shape, frame.Instance);
                if (blas == nullptr)
                {
                    continue;
                }
                dynamics.push_back({ &frame.Instance, frame.Instance.World, blas->Root, blas->LocalMin, blas->LocalMax });
                if (slot != m_InstanceSlots.end())
                {
                    hiddenSlots.push_back(slot->second);
                }
            }
        }
        // 場面から消えた物の記録は、ときどきまとめて捨てている（消えた物の住所に、別の物が作られることもあるため）。
        // このフレームで集めた記録（frames の Record）を使い終えてから捨てている
        if (m_FrameIndex % CleanupFrames == 0)
        {
            std::erase_if(m_Objects, [this](const auto& entry) { return entry.second.LastSeenFrame != m_FrameIndex; });
        }

        // 4) 色と光る色は毎フレーム送っている（照明のちらつきや停電を、作り直さずにすぐ映すため）。
        //    1段目の物の番号の後ろに、2段目の物の番号を続けている
        const uint32_t staticSlots = static_cast<uint32_t>(m_BuiltInstances.size());
        const uint32_t needed = staticSlots + static_cast<uint32_t>(dynamics.size());
        if (needed > 0)
        {
            if (m_SurfaceBuffer == nullptr || m_SurfaceCapacity < needed)
            {
                m_SurfaceCapacity = (std::max)(MinSurfaceCapacity, needed * 2);
                if (!CreateDynamicBuffer(m_SurfaceCapacity * PartsPerInstance * VectorsPerSurface, sizeof(Vector4),
                    m_SurfaceBuffer, m_SurfaceView))
                {
                    m_SurfaceCapacity = 0;
                }
            }
            D3D11_MAPPED_SUBRESOURCE mapped{};
            ID3D11DeviceContext* context = Renderer::GetDeviceContext();
            if (m_SurfaceBuffer != nullptr &&
                SUCCEEDED(context->Map(m_SurfaceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            {
                auto* surfaces = static_cast<Vector4*>(mapped.pData);
                const auto writeSlot = [surfaces](uint32_t slotIndex, const Object::RayTracingInstance& instance)
                {
                    Vector4* slot = surfaces + slotIndex * PartsPerInstance * VectorsPerSurface;
                    for (uint32_t part = 0; part < PartsPerInstance; ++part)
                    {
                        slot[part * VectorsPerSurface] = instance.Albedo[part];
                        Vector4 emission = instance.Emission[part];
                        emission.w = 0.0f;
                        slot[part * VectorsPerSurface + 1] = emission;
                    }
                };
                // 今は場面にない物（消えた物）は黒にしておく（次の作り直しで BVH から外れる）
                std::fill(surfaces, surfaces + needed * PartsPerInstance * VectorsPerSurface, Vector4::Zero);
                for (const FrameInstance<ObjectState>& frame : frames)
                {
                    const auto found = m_InstanceSlots.find(frame.Owner);
                    if (found != m_InstanceSlots.end())
                    {
                        writeSlot(found->second, frame.Instance);
                    }
                }
                for (const uint32_t hidden : hiddenSlots)
                {
                    for (uint32_t part = 0; part < PartsPerInstance; ++part)
                    {
                        surfaces[(hidden * PartsPerInstance + part) * VectorsPerSurface + 1].w = HiddenSurfaceFlag;
                    }
                }
                for (uint32_t index = 0; index < dynamics.size(); ++index)
                {
                    writeSlot(staticSlots + index, *dynamics[index].Source);
                }
                context->Unmap(m_SurfaceBuffer.Get(), 0);
            }
        }

        // 5) 2段目の置き方と TLAS を送っている
        UploadDynamic(dynamics, staticSlots);
        Bind(true);
    }

    // 物の三角形を、matrix で変えた座標で作っている（Surface には部位の番号 0・1 だけを入れ、物の番号は後で足す）
    std::shared_ptr<const std::vector<RayTracingScene::SourceTriangle>> RayTracingScene::MakeTriangles(
        const Object::RayTracingInstance& instance, const Matrix& matrix)
    {
        auto triangles = std::make_shared<std::vector<SourceTriangle>>();
        const auto& vertices = *instance.Vertices;
        const auto& indices = *instance.Indices;
        const uint32_t indexCount = (std::min)(instance.IndexCount, static_cast<uint32_t>(indices.size()));
        triangles->reserve(indexCount / 3);
        for (uint32_t index = 0; index + 2 < indexCount; index += 3)
        {
            const VERTEX_3D& a = vertices[indices[index]];
            const VERTEX_3D& b = vertices[indices[index + 1]];
            const VERTEX_3D& c = vertices[indices[index + 2]];
            SourceTriangle triangle{};
            triangle.P0 = Vector3::Transform(a.position, matrix);
            triangle.P1 = Vector3::Transform(b.position, matrix);
            triangle.P2 = Vector3::Transform(c.position, matrix);
            triangle.Surface = index >= instance.PartSplit ? 1u : 0u;
            triangle.PackedColor = PackColor((a.color + b.color + c.color) * (1.0f / 3.0f));
            triangles->push_back(triangle);
        }
        return triangles;
    }

    uint64_t RayTracingScene::HashShape(const Object::RayTracingInstance& instance)
    {
        uint64_t hash = HashOffset;
        const uint32_t indexCount = (std::min)(instance.IndexCount, static_cast<uint32_t>(instance.Indices->size()));
        HashBytes(hash, instance.Vertices->data(), instance.Vertices->size() * sizeof(VERTEX_3D));
        HashBytes(hash, instance.Indices->data(), indexCount * sizeof(unsigned int));
        HashBytes(hash, &instance.PartSplit, sizeof(instance.PartSplit));
        // 0 は「まだ求めていない」に使うので、避けている
        return hash == 0 ? 1 : hash;
    }

    RayTracingScene::Tree RayTracingScene::BuildTree(std::vector<SourceTriangle> triangles)
    {
        Tree tree;
        const uint32_t triangleCount = static_cast<uint32_t>(triangles.size());
        if (triangleCount == 0)
        {
            return tree;
        }

        // 三角形ごとの箱と中心（分け方は中心の位置で決める）
        std::vector<Bounds> triangleBounds(triangleCount);
        std::vector<Vector3> centroids(triangleCount);
        for (uint32_t index = 0; index < triangleCount; ++index)
        {
            const SourceTriangle& triangle = triangles[index];
            triangleBounds[index].Grow(triangle.P0);
            triangleBounds[index].Grow(triangle.P1);
            triangleBounds[index].Grow(triangle.P2);
            centroids[index] = (triangle.P0 + triangle.P1 + triangle.P2) * (1.0f / 3.0f);
        }
        // 三角形の並び（葉ごとに続けて並ぶよう、分けるたびに入れ替える）
        std::vector<uint32_t> order(triangleCount);
        std::iota(order.begin(), order.end(), 0u);

        // ノードの箱：そのノードに入っている三角形の箱を合わせたもの
        std::vector<Bounds> nodeBounds;
        std::vector<GpuNode>& nodes = tree.Nodes;
        nodes.reserve(static_cast<std::size_t>(triangleCount) * 2);
        nodeBounds.reserve(static_cast<std::size_t>(triangleCount) * 2);
        const auto addNode = [&](uint32_t first, uint32_t count)
        {
            Bounds bounds;
            for (uint32_t index = first; index < first + count; ++index)
            {
                bounds.Grow(triangleBounds[order[index]]);
            }
            GpuNode node{};
            node.LeftOrFirst = first;
            node.Count = count;
            nodes.push_back(node);
            nodeBounds.push_back(bounds);
            return static_cast<uint32_t>(nodes.size() - 1);
        };
        addNode(0, triangleCount);

        // 分ける順番（再帰の代わりに、自分で持つスタック）
        std::vector<uint32_t> stack;
        stack.push_back(0);
        while (!stack.empty())
        {
            const uint32_t nodeIndex = stack.back();
            stack.pop_back();
            const uint32_t first = nodes[nodeIndex].LeftOrFirst;
            const uint32_t count = nodes[nodeIndex].Count;
            if (count <= LeafTriangleCount)
            {
                continue;
            }

            // 三角形の中心が入る範囲（この範囲を12区切りにする）
            Bounds centroidBounds;
            for (uint32_t index = first; index < first + count; ++index)
            {
                centroidBounds.Grow(centroids[order[index]]);
            }

            // SAH：分けた左右の「箱の表面積 × 三角形の数」の合計が一番小さい区切りを、3つの軸の12区切りから選ぶ
            float bestCost = (std::numeric_limits<float>::max)();
            int bestAxis = -1;
            int bestSplit = 0;
            for (int axis = 0; axis < 3; ++axis)
            {
                const float axisMin = Axis(centroidBounds.Min, axis);
                const float axisMax = Axis(centroidBounds.Max, axis);
                if (axisMax - axisMin <= 0.0f)
                {
                    continue;
                }
                std::array<Bounds, SahBinCount> binBounds{};
                std::array<uint32_t, SahBinCount> binCounts{};
                const float binScale = SahBinCount / (axisMax - axisMin);
                for (uint32_t index = first; index < first + count; ++index)
                {
                    const uint32_t triangle = order[index];
                    const int bin = (std::min)(SahBinCount - 1,
                        static_cast<int>((Axis(centroids[triangle], axis) - axisMin) * binScale));
                    binCounts[bin]++;
                    binBounds[bin].Grow(triangleBounds[triangle]);
                }
                // 左から足した面積と数、右から足した面積と数を作り、区切りごとの費用を求めている
                std::array<float, SahBinCount - 1> leftArea{};
                std::array<uint32_t, SahBinCount - 1> leftCount{};
                Bounds leftBox;
                uint32_t leftSum = 0;
                for (int bin = 0; bin < SahBinCount - 1; ++bin)
                {
                    leftSum += binCounts[bin];
                    leftBox.Grow(binBounds[bin]);
                    leftCount[bin] = leftSum;
                    leftArea[bin] = leftBox.Area();
                }
                Bounds rightBox;
                uint32_t rightSum = 0;
                for (int bin = SahBinCount - 1; bin > 0; --bin)
                {
                    rightSum += binCounts[bin];
                    rightBox.Grow(binBounds[bin]);
                    const int split = bin - 1;
                    if (leftCount[split] == 0 || rightSum == 0)
                    {
                        continue;
                    }
                    const float cost = leftArea[split] * leftCount[split] + rightBox.Area() * rightSum;
                    if (cost < bestCost)
                    {
                        bestCost = cost;
                        bestAxis = axis;
                        bestSplit = split;
                    }
                }
            }
            // 分けても速くならない（分けない費用 = 箱の面積 × 数 より大きい）なら、葉のままにしている
            const float leafCost = nodeBounds[nodeIndex].Area() * count;
            if (bestAxis < 0 || bestCost >= leafCost)
            {
                continue;
            }

            // 選んだ区切りより左の三角形を前へ、右を後ろへ並べ替えている
            const float axisMin = Axis(centroidBounds.Min, bestAxis);
            const float binScale = SahBinCount / (Axis(centroidBounds.Max, bestAxis) - axisMin);
            const auto middle = std::partition(order.begin() + first, order.begin() + first + count,
                [&](uint32_t triangle)
                {
                    const int bin = (std::min)(SahBinCount - 1,
                        static_cast<int>((Axis(centroids[triangle], bestAxis) - axisMin) * binScale));
                    return bin <= bestSplit;
                });
            const uint32_t leftCountFinal = static_cast<uint32_t>(middle - (order.begin() + first));
            if (leftCountFinal == 0 || leftCountFinal == count)
            {
                continue;
            }
            // 左右の子を続けて並べている（シェーダーは右の子を「左の子 + 1」で見つける）
            const uint32_t leftChild = addNode(first, leftCountFinal);
            addNode(first + leftCountFinal, count - leftCountFinal);
            nodes[nodeIndex].LeftOrFirst = leftChild;
            nodes[nodeIndex].Count = 0;
            stack.push_back(leftChild + 1);
            stack.push_back(leftChild);
        }

        // ノードの箱と、葉の順に並べた三角形を GPU の形にしている
        for (std::size_t index = 0; index < nodes.size(); ++index)
        {
            WriteNodeBounds(nodes[index], nodeBounds[index]);
        }
        tree.Triangles.resize(triangleCount);
        for (uint32_t index = 0; index < triangleCount; ++index)
        {
            const SourceTriangle& source = triangles[order[index]];
            const Vector3 edge1 = source.P1 - source.P0;
            const Vector3 edge2 = source.P2 - source.P0;
            GpuTriangle& triangle = tree.Triangles[index];
            triangle.V0[0] = source.P0.x;
            triangle.V0[1] = source.P0.y;
            triangle.V0[2] = source.P0.z;
            triangle.Edge1[0] = edge1.x;
            triangle.Edge1[1] = edge1.y;
            triangle.Edge1[2] = edge1.z;
            triangle.Edge2[0] = edge2.x;
            triangle.Edge2[1] = edge2.y;
            triangle.Edge2[2] = edge2.z;
            triangle.Surface = source.Surface;
            triangle.PackedColor = source.PackedColor;
            triangle.Padding = 0;
        }
        return tree;
    }

    RayTracingScene::BuildResult RayTracingScene::Build(
        std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces, std::vector<const Object*> instances,
        std::vector<Matrix> worlds, std::vector<uint64_t> identities)
    {
        const auto start = std::chrono::steady_clock::now();
        BuildResult result;
        result.Instances = std::move(instances);
        result.Worlds = std::move(worlds);
        result.Identities = std::move(identities);
        // 物ごとの三角形をつなぎ、材質の番号（物の番号 × 2 + 部位）を付けている
        std::vector<SourceTriangle> triangles;
        for (uint32_t slot = 0; slot < pieces.size(); ++slot)
        {
            if (pieces[slot] == nullptr)
            {
                continue;
            }
            for (const SourceTriangle& piece : *pieces[slot])
            {
                if (triangles.size() >= MaxTriangles)
                {
                    break;
                }
                SourceTriangle triangle = piece;
                triangle.Surface = slot * PartsPerInstance + piece.Surface;
                triangles.push_back(triangle);
            }
        }
        result.Bvh = BuildTree(std::move(triangles));
        result.Milliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        return result;
    }

    void RayTracingScene::Upload(BuildResult&& result)
    {
        m_BuiltInstances = std::move(result.Instances);
        m_BuiltWorlds = std::move(result.Worlds);
        m_BuiltIdentities = std::move(result.Identities);
        m_InstanceSlots.clear();
        for (uint32_t slot = 0; slot < m_BuiltInstances.size(); ++slot)
        {
            m_InstanceSlots[m_BuiltInstances[slot]] = slot;
        }
        m_TriangleCount = static_cast<uint32_t>(result.Bvh.Triangles.size());
        m_NodeCount = static_cast<uint32_t>(result.Bvh.Nodes.size());
        m_LastBuildMilliseconds = result.Milliseconds;
        ++m_BuildCount;

        // 作った後は変えないので、GPU だけが読む（IMMUTABLE）バッファにしている
        if (!CreateImmutableBuffer(result.Bvh.Nodes.data(), m_NodeCount, sizeof(GpuNode), m_NodeBuffer, m_NodeView) ||
            !CreateImmutableBuffer(result.Bvh.Triangles.data(), m_TriangleCount, sizeof(GpuTriangle), m_TriangleBuffer, m_TriangleView))
        {
            m_NodeView.Reset();
            m_NodeBuffer.Reset();
            m_TriangleView.Reset();
            m_TriangleBuffer.Reset();
            m_TriangleCount = 0;
            m_NodeCount = 0;
        }
    }

    const RayTracingScene::BlasEntry* RayTracingScene::FindOrBuildBlas(uint64_t shape, const Object::RayTracingInstance& instance)
    {
        const auto found = m_BlasEntries.find(shape);
        if (found != m_BlasEntries.end())
        {
            return &found->second;
        }
        // 物の座標のまま（単位行列で）三角形を作り、木にしてから、溜めた配列の後ろへつなげている。
        // つなげるときに、内側のノードの子の番号と葉の三角形の番号を、溜めた配列の中の番号へずらしている
        const auto local = MakeTriangles(instance, Matrix::Identity);
        Tree tree = BuildTree(*local);
        if (tree.Nodes.empty())
        {
            return nullptr;
        }
        const uint32_t nodeOffset = static_cast<uint32_t>(m_BlasPool.Nodes.size());
        const uint32_t triangleOffset = static_cast<uint32_t>(m_BlasPool.Triangles.size());
        for (GpuNode& node : tree.Nodes)
        {
            node.LeftOrFirst += node.Count == 0 ? nodeOffset : triangleOffset;
        }
        const GpuNode& root = tree.Nodes.front();
        BlasEntry entry{ nodeOffset,
            Vector3(root.BoundsMin[0], root.BoundsMin[1], root.BoundsMin[2]),
            Vector3(root.BoundsMax[0], root.BoundsMax[1], root.BoundsMax[2]) };
        m_BlasPool.Nodes.insert(m_BlasPool.Nodes.end(), tree.Nodes.begin(), tree.Nodes.end());
        m_BlasPool.Triangles.insert(m_BlasPool.Triangles.end(), tree.Triangles.begin(), tree.Triangles.end());
        m_BlasPoolDirty = true;
        return &m_BlasEntries.emplace(shape, entry).first->second;
    }

    void RayTracingScene::UploadDynamic(std::vector<DynamicInstance>& dynamics, uint32_t surfaceBase)
    {
        m_DynamicInstanceCount = static_cast<uint32_t>(dynamics.size());
        // BLAS を足したフレームだけ、溜めた配列を GPU へ送り直している
        if (m_BlasPoolDirty)
        {
            m_BlasPoolDirty = false;
            CreateImmutableBuffer(m_BlasPool.Nodes.data(), static_cast<uint32_t>(m_BlasPool.Nodes.size()), sizeof(GpuNode),
                m_BlasNodeBuffer, m_BlasNodeView);
            CreateImmutableBuffer(m_BlasPool.Triangles.data(), static_cast<uint32_t>(m_BlasPool.Triangles.size()),
                sizeof(GpuTriangle), m_BlasTriangleBuffer, m_BlasTriangleView);
        }
        if (dynamics.empty())
        {
            return;
        }
        if (m_InstanceBuffer == nullptr &&
            !CreateDynamicBuffer(MaxDynamicInstances, sizeof(GpuInstance), m_InstanceBuffer, m_InstanceView))
        {
            return;
        }
        if (m_TlasNodeBuffer == nullptr &&
            !CreateDynamicBuffer(MaxDynamicInstances * 2, sizeof(GpuNode), m_TlasNodeBuffer, m_TlasNodeView))
        {
            return;
        }

        // 物ごとのワールドの箱：物の座標の箱の8つの角をワールドへ移して囲んでいる
        const uint32_t count = static_cast<uint32_t>(dynamics.size());
        std::vector<Bounds> bounds(count);
        std::vector<Vector3> centers(count);
        for (uint32_t index = 0; index < count; ++index)
        {
            const DynamicInstance& dynamic = dynamics[index];
            for (int corner = 0; corner < BoxCornerCount; ++corner)
            {
                const Vector3 local((corner & 1) ? dynamic.LocalMax.x : dynamic.LocalMin.x,
                    (corner & 2) ? dynamic.LocalMax.y : dynamic.LocalMin.y,
                    (corner & 4) ? dynamic.LocalMax.z : dynamic.LocalMin.z);
                bounds[index].Grow(Vector3::Transform(local, dynamic.World));
            }
            centers[index] = (bounds[index].Min + bounds[index].Max) * 0.5f;
        }

        // TLAS：物の箱を、中心の並びの真ん中で2つに分けていく（物の数が少ないので、SAH を使わずに真ん中で分けている）
        std::vector<uint32_t> order(count);
        std::iota(order.begin(), order.end(), 0u);
        std::vector<GpuNode> nodes;
        std::vector<Bounds> nodeBounds;
        nodes.reserve(static_cast<std::size_t>(count) * 2);
        nodeBounds.reserve(static_cast<std::size_t>(count) * 2);
        const auto addNode = [&](uint32_t first, uint32_t nodeCount)
        {
            Bounds box;
            for (uint32_t index = first; index < first + nodeCount; ++index)
            {
                box.Grow(bounds[order[index]]);
            }
            GpuNode node{};
            node.LeftOrFirst = first;
            node.Count = nodeCount;
            nodes.push_back(node);
            nodeBounds.push_back(box);
            return static_cast<uint32_t>(nodes.size() - 1);
        };
        addNode(0, count);
        std::vector<uint32_t> stack{ 0 };
        while (!stack.empty())
        {
            const uint32_t nodeIndex = stack.back();
            stack.pop_back();
            const uint32_t first = nodes[nodeIndex].LeftOrFirst;
            const uint32_t nodeCount = nodes[nodeIndex].Count;
            if (nodeCount <= TlasLeafInstanceCount)
            {
                continue;
            }
            Bounds centerBounds;
            for (uint32_t index = first; index < first + nodeCount; ++index)
            {
                centerBounds.Grow(centers[order[index]]);
            }
            const Vector3 extent = centerBounds.Max - centerBounds.Min;
            const int axis = extent.x >= extent.y && extent.x >= extent.z ? 0 : (extent.y >= extent.z ? 1 : 2);
            const uint32_t half = nodeCount / 2;
            std::nth_element(order.begin() + first, order.begin() + first + half, order.begin() + first + nodeCount,
                [&](uint32_t a, uint32_t b) { return Axis(centers[a], axis) < Axis(centers[b], axis); });
            const uint32_t leftChild = addNode(first, half);
            addNode(first + half, nodeCount - half);
            nodes[nodeIndex].LeftOrFirst = leftChild;
            nodes[nodeIndex].Count = 0;
            stack.push_back(leftChild + 1);
            stack.push_back(leftChild);
        }
        for (std::size_t index = 0; index < nodes.size(); ++index)
        {
            WriteNodeBounds(nodes[index], nodeBounds[index]);
        }

        // 物の置き方：TLAS の葉の順に並べ、ワールドから物の座標への行列（逆行列）を、シェーダーが行ごとに読める形にしている。
        // SimpleMath は横ベクトル（点 × 行列）なので、物の座標の x は「逆行列の1列目と点の内積 + 4行目の x」
        std::vector<GpuInstance> instances(count);
        for (uint32_t index = 0; index < count; ++index)
        {
            const uint32_t source = order[index];
            const Matrix inverse = dynamics[source].World.Invert();
            GpuInstance& instance = instances[index];
            for (int row = 0; row < 3; ++row)
            {
                instance.WorldToObject[row][0] = inverse.m[0][row];
                instance.WorldToObject[row][1] = inverse.m[1][row];
                instance.WorldToObject[row][2] = inverse.m[2][row];
                instance.WorldToObject[row][3] = inverse.m[3][row];
            }
            instance.BlasRoot = dynamics[source].BlasRoot;
            instance.SurfaceBase = (surfaceBase + source) * PartsPerInstance;
            instance.Padding[0] = 0;
            instance.Padding[1] = 0;
        }
        WriteDynamicBuffer(m_InstanceBuffer.Get(), instances);
        WriteDynamicBuffer(m_TlasNodeBuffer.Get(), nodes);
    }

    void RayTracingScene::Bind(bool enabled)
    {
        // ノードが1つもない（まだ作っていない・場面に何もない）ときも外している。シェーダーは数が0なら部屋の形の反射に戻る。
        // 2段目は、このフレームに動いている物があるときだけ TLAS を設定している（ないときは外し、シェーダーは2段目を調べない）
        const bool ready = enabled && m_NodeView != nullptr && m_TriangleView != nullptr && m_SurfaceView != nullptr;
        const bool dynamicReady = ready && m_DynamicInstanceCount > 0 && m_BlasNodeView != nullptr &&
            m_BlasTriangleView != nullptr && m_InstanceView != nullptr && m_TlasNodeView != nullptr;
        ID3D11ShaderResourceView* views[SIGNAL_LOST_RT_VIEW_COUNT] = {
            ready ? m_NodeView.Get() : nullptr,
            ready ? m_TriangleView.Get() : nullptr,
            ready ? m_SurfaceView.Get() : nullptr,
            dynamicReady ? m_BlasNodeView.Get() : nullptr,
            dynamicReady ? m_BlasTriangleView.Get() : nullptr,
            dynamicReady ? m_InstanceView.Get() : nullptr,
            dynamicReady ? m_TlasNodeView.Get() : nullptr,
        };
        Renderer::GetDeviceContext()->PSSetShaderResources(SIGNAL_LOST_RT_NODES_SLOT, SIGNAL_LOST_RT_VIEW_COUNT, views);
    }
}
