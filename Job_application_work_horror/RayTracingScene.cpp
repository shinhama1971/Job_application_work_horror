// ============================================================================
// ファイルの役割: 反射のレイトレーシングに使う BVH を作り、GPU へ送っている（RayTracingScene.h に全体の説明）。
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

    // 物から受け取ったレイトレの形を、毎フレーム集めた1件
    struct FrameInstance
    {
        const Object* Owner;
        Object::RayTracingInstance Instance;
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
        Bind(false);
        m_NodeView.Reset();
        m_NodeBuffer.Reset();
        m_TriangleView.Reset();
        m_TriangleBuffer.Reset();
        m_SurfaceView.Reset();
        m_SurfaceBuffer.Reset();
        m_SurfaceCapacity = 0;
        m_BuiltInstances.clear();
        m_InstanceSlots.clear();
        m_Objects.clear();
    }

    void RayTracingScene::Update(const std::vector<std::unique_ptr<Object>>& objects, bool enabled)
    {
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

        // 2) 今の形の値を求め、今の BVH と違い、作っている途中でもなければ、別のスレッドで作り直している。
        //    揺れる照明・ガタつく扉のように動いている物は、BVH に入れない（入れると毎フレーム作り直しになるため）。
        //    動いている間は、これまでどおり画面の中の SSR と小物の箱で映り、SettleFrames フレーム止まったら BVH に入る。
        //    物ごとのワールド座標の三角形は覚えておき、形が変わった物だけを計算し直している
        //    （全部の物を毎回計算すると、1面の約27万個で13ミリ秒かかり、作り直すたびにカクついたため）
        ++m_FrameIndex;
        std::vector<FrameInstance> instances;
        instances.reserve(objects.size());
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
                state.Triangles.reset();
            }
            else if (state.StillFrames < SettleFrames)
            {
                ++state.StillFrames;
            }
            state.LastSeenFrame = m_FrameIndex;
            if (state.StillFrames < SettleFrames)
            {
                continue;
            }
            const void* vertexData = instance.Vertices->data();
            const std::size_t vertexCount = instance.Vertices->size();
            if (state.Triangles == nullptr || state.IndexCount != instance.IndexCount || state.PartSplit != instance.PartSplit ||
                state.VertexData != vertexData || state.VertexCount != vertexCount)
            {
                state.IndexCount = instance.IndexCount;
                state.PartSplit = instance.PartSplit;
                state.VertexData = vertexData;
                state.VertexCount = vertexCount;
                state.Triangles = MakeWorldTriangles(instance);
            }
            HashBytes(signature, &owner, sizeof(owner));
            HashBytes(signature, &instance.World, sizeof(instance.World));
            HashBytes(signature, &instance.IndexCount, sizeof(instance.IndexCount));
            HashBytes(signature, &instance.PartSplit, sizeof(instance.PartSplit));
            HashBytes(signature, &vertexData, sizeof(vertexData));
            HashBytes(signature, &vertexCount, sizeof(vertexCount));
            instances.push_back({ owner, instance });
        }
        // 場面から消えた物の記録は、ときどきまとめて捨てている（消えた物の住所に、別の物が作られることもあるため）
        if (m_FrameIndex % CleanupFrames == 0)
        {
            std::erase_if(m_Objects, [this](const auto& entry) { return entry.second.LastSeenFrame != m_FrameIndex; });
        }
        if (signature != m_BuiltSignature && !m_PendingBuild.valid())
        {
            // 別のスレッドへは、物ごとの三角形を共有で渡すだけにしている（つなぎ合わせと材質の番号付けは別のスレッドで行う）
            std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces;
            std::vector<const Object*> owners;
            pieces.reserve(instances.size());
            owners.reserve(instances.size());
            for (const FrameInstance& frame : instances)
            {
                owners.push_back(frame.Owner);
                pieces.push_back(m_Objects[frame.Owner].Triangles);
            }
            m_PendingSignature = signature;
            m_PendingBuild = std::async(std::launch::async, &RayTracingScene::Build, std::move(pieces), std::move(owners));
        }

        // 3) 色と光る色は毎フレーム送っている（照明のちらつきや停電を、作り直さずにすぐ映すため）
        if (!m_BuiltInstances.empty())
        {
            const uint32_t needed = static_cast<uint32_t>(m_BuiltInstances.size());
            if (m_SurfaceBuffer == nullptr || m_SurfaceCapacity < needed)
            {
                m_SurfaceCapacity = (std::max)(MinSurfaceCapacity, needed * 2);
                D3D11_BUFFER_DESC desc{};
                desc.ByteWidth = m_SurfaceCapacity * PartsPerInstance * VectorsPerSurface * sizeof(Vector4);
                desc.Usage = D3D11_USAGE_DYNAMIC;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
                desc.StructureByteStride = sizeof(Vector4);
                m_SurfaceBuffer.Reset();
                m_SurfaceView.Reset();
                ID3D11Device* device = Renderer::GetDevice();
                if (FAILED(device->CreateBuffer(&desc, nullptr, m_SurfaceBuffer.GetAddressOf())) ||
                    FAILED(device->CreateShaderResourceView(m_SurfaceBuffer.Get(), nullptr, m_SurfaceView.GetAddressOf())))
                {
                    m_SurfaceBuffer.Reset();
                    m_SurfaceView.Reset();
                    m_SurfaceCapacity = 0;
                }
            }
            D3D11_MAPPED_SUBRESOURCE mapped{};
            ID3D11DeviceContext* context = Renderer::GetDeviceContext();
            if (m_SurfaceBuffer != nullptr &&
                SUCCEEDED(context->Map(m_SurfaceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            {
                auto* surfaces = static_cast<Vector4*>(mapped.pData);
                // 今は場面にない物（消えた物）は黒にしておく（次の作り直しで BVH から外れる）
                std::fill(surfaces, surfaces + needed * PartsPerInstance * VectorsPerSurface, Vector4::Zero);
                for (const FrameInstance& frame : instances)
                {
                    const auto found = m_InstanceSlots.find(frame.Owner);
                    if (found == m_InstanceSlots.end())
                    {
                        continue;
                    }
                    Vector4* slot = surfaces + found->second * PartsPerInstance * VectorsPerSurface;
                    for (uint32_t part = 0; part < PartsPerInstance; ++part)
                    {
                        slot[part * VectorsPerSurface] = frame.Instance.Albedo[part];
                        slot[part * VectorsPerSurface + 1] = frame.Instance.Emission[part];
                    }
                }
                context->Unmap(m_SurfaceBuffer.Get(), 0);
            }
        }

        Bind(true);
    }

    // 物の三角形を、ワールド座標にして作っている（Surface には部位の番号 0・1 だけを入れ、物の番号は作り直すときに足す）
    std::shared_ptr<const std::vector<RayTracingScene::SourceTriangle>> RayTracingScene::MakeWorldTriangles(
        const Object::RayTracingInstance& instance)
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
            triangle.P0 = Vector3::Transform(a.position, instance.World);
            triangle.P1 = Vector3::Transform(b.position, instance.World);
            triangle.P2 = Vector3::Transform(c.position, instance.World);
            triangle.Surface = index >= instance.PartSplit ? 1u : 0u;
            triangle.PackedColor = PackColor((a.color + b.color + c.color) * (1.0f / 3.0f));
            triangles->push_back(triangle);
        }
        return triangles;
    }

    RayTracingScene::BuildResult RayTracingScene::Build(
        std::vector<std::shared_ptr<const std::vector<SourceTriangle>>> pieces, std::vector<const Object*> instances)
    {
        const auto start = std::chrono::steady_clock::now();
        BuildResult result;
        result.Instances = std::move(instances);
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
        const uint32_t triangleCount = static_cast<uint32_t>(triangles.size());
        if (triangleCount == 0)
        {
            return result;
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
        std::vector<GpuNode> nodes;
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
            const Bounds& bounds = nodeBounds[index];
            nodes[index].BoundsMin[0] = bounds.Min.x - BoundsPadding;
            nodes[index].BoundsMin[1] = bounds.Min.y - BoundsPadding;
            nodes[index].BoundsMin[2] = bounds.Min.z - BoundsPadding;
            nodes[index].BoundsMax[0] = bounds.Max.x + BoundsPadding;
            nodes[index].BoundsMax[1] = bounds.Max.y + BoundsPadding;
            nodes[index].BoundsMax[2] = bounds.Max.z + BoundsPadding;
        }
        result.Triangles.resize(triangleCount);
        for (uint32_t index = 0; index < triangleCount; ++index)
        {
            const SourceTriangle& source = triangles[order[index]];
            const Vector3 edge1 = source.P1 - source.P0;
            const Vector3 edge2 = source.P2 - source.P0;
            GpuTriangle& triangle = result.Triangles[index];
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
        result.Nodes = std::move(nodes);
        result.Milliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        return result;
    }

    void RayTracingScene::Upload(BuildResult&& result)
    {
        m_NodeView.Reset();
        m_NodeBuffer.Reset();
        m_TriangleView.Reset();
        m_TriangleBuffer.Reset();
        m_BuiltInstances = std::move(result.Instances);
        m_InstanceSlots.clear();
        for (uint32_t slot = 0; slot < m_BuiltInstances.size(); ++slot)
        {
            m_InstanceSlots[m_BuiltInstances[slot]] = slot;
        }
        m_TriangleCount = static_cast<uint32_t>(result.Triangles.size());
        m_NodeCount = static_cast<uint32_t>(result.Nodes.size());
        m_LastBuildMilliseconds = result.Milliseconds;
        ++m_BuildCount;
        if (result.Triangles.empty() || result.Nodes.empty())
        {
            m_TriangleCount = 0;
            m_NodeCount = 0;
            return;
        }

        // 作った後は変えないので、GPU だけが読む（IMMUTABLE）バッファにしている
        ID3D11Device* device = Renderer::GetDevice();
        const auto createStructured = [device](const void* data, uint32_t count, uint32_t stride,
            Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view)
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = count * stride;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            desc.StructureByteStride = stride;
            D3D11_SUBRESOURCE_DATA initial{};
            initial.pSysMem = data;
            if (FAILED(device->CreateBuffer(&desc, &initial, buffer.GetAddressOf())) ||
                FAILED(device->CreateShaderResourceView(buffer.Get(), nullptr, view.GetAddressOf())))
            {
                buffer.Reset();
                view.Reset();
                return false;
            }
            return true;
        };
        if (!createStructured(result.Nodes.data(), m_NodeCount, sizeof(GpuNode), m_NodeBuffer, m_NodeView) ||
            !createStructured(result.Triangles.data(), m_TriangleCount, sizeof(GpuTriangle), m_TriangleBuffer, m_TriangleView))
        {
            m_NodeView.Reset();
            m_NodeBuffer.Reset();
            m_TriangleCount = 0;
            m_NodeCount = 0;
        }
    }

    void RayTracingScene::Bind(bool enabled)
    {
        // ノードが1つもない（まだ作っていない・場面に何もない）ときも外している。シェーダーは数が0なら部屋の形の反射に戻る
        const bool ready = enabled && m_NodeView != nullptr && m_TriangleView != nullptr && m_SurfaceView != nullptr;
        ID3D11ShaderResourceView* views[] = {
            ready ? m_NodeView.Get() : nullptr,
            ready ? m_TriangleView.Get() : nullptr,
            ready ? m_SurfaceView.Get() : nullptr,
        };
        Renderer::GetDeviceContext()->PSSetShaderResources(SIGNAL_LOST_RT_NODES_SLOT, 3, views);
    }
}
