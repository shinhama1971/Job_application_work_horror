// ============================================================================
// ファイルの役割: 反射のレイトレーシング。CPU（RayTracingScene）が作った2段の BVH をたどり、光線が当たる一番近い三角形を探す。
// 主な技術: スタックを使った BVH のたどり方（近い子から先に調べる）、スラブ法による光線と箱の判定、
//           Möller–Trumbore の光線と三角形の判定、TLAS（物の箱の木）から BLAS（物の座標の木）への光線の座標変換
//
// ・DirectX 12 の DXR では、この「BVH をたどって三角形に当てる」処理を GPU の専用の回路（RT コア）がやる。
//   DirectX 11 にはないので、同じことをピクセルシェーダーで書いている。
// ・1段目（止まっている物）はワールド座標の大きな木、2段目（動いている物）は TLAS と物ごとの BLAS。
//   2段目は、光線を物の座標へ変えて BLAS をたどる。向きは正規化し直さないので、当たった距離 t はワールドの光線の距離のまま比べられる。
// ・BVH がまだない（作っている途中・使わない設定）ときはノードの数が 0 になり、呼ぶ側は部屋の形の反射に戻る。
// ============================================================================

#ifndef SIGNAL_LOST_RAY_TRACING_BVH_HLSLI
#define SIGNAL_LOST_RAY_TRACING_BVH_HLSLI
#include "renderingConfig.hlsli"

// RayTracingScene::GpuNode と同じ並び。Count が 0 なら内側のノード（LeftOrFirst = 左の子。右の子はその次）、
// 1以上なら葉（LeftOrFirst = 最初の三角形。TLAS では最初の物）
struct RtNode
{
    float3 BoundsMin;
    uint LeftOrFirst;
    float3 BoundsMax;
    uint Count;
};

// RayTracingScene::GpuTriangle と同じ並び。1つ目の頂点と2辺、材質の番号、頂点の色（RGBA 8ビットずつ）。
// 1段目の Surface は「物の番号 × 2 + 部位」、BLAS の Surface は部位（0・1）だけ
struct RtTriangle
{
    float3 V0;
    uint Surface;
    float3 Edge1;
    uint PackedColor;
    float3 Edge2;
    uint Padding;
};

// RayTracingScene::GpuInstance と同じ並び。ワールドから物の座標への行列の3行（w は平行移動）、BLAS の根、材質の番号の始まり
struct RtInstance
{
    float4 WorldToObject0;
    float4 WorldToObject1;
    float4 WorldToObject2;
    uint BlasRoot;
    uint SurfaceBase;
    uint2 Padding;
};

StructuredBuffer<RtNode> g_RtNodes : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_NODES_SLOT));
StructuredBuffer<RtTriangle> g_RtTriangles : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_TRIANGLES_SLOT));
// 材質の番号ごとに2つ：色（rgb、w = 1 なら建物の壁の模様を付ける）と、光る色（rgb、w = 1 なら1段目のこの三角形を隠す）
StructuredBuffer<float4> g_RtSurfaces : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_SURFACES_SLOT));
// 2段目：BLAS のノードと三角形（物の座標）、物の置き方、TLAS のノード
StructuredBuffer<RtNode> g_RtBlasNodes : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_BLAS_NODES_SLOT));
StructuredBuffer<RtTriangle> g_RtBlasTriangles : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_BLAS_TRIANGLES_SLOT));
StructuredBuffer<RtInstance> g_RtInstances : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_INSTANCES_SLOT));
StructuredBuffer<RtNode> g_RtTlasNodes : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_TLAS_NODES_SLOT));

// あとで調べる子のノードを積むスタックの大きさ（木の深さより大きければよい。SAH の木は30段ほど。TLAS は物が64個までなので8段ほど）
#define RT_STACK_SIZE 32
#define RT_TLAS_STACK_SIZE 16
// 1本の光線で調べるノードの数の上限（GPU の時間が場面によって跳ね上がらないように。超えたら、それまでの一番近い当たりを使う）
#define RT_MAX_NODE_VISITS 256
// 影の光線で調べるノードの数の上限（影の光線は1つの当たりで済むので、反射の光線より少なくしている）
#define RT_MAX_SHADOW_NODE_VISITS 160
// 2段目：TLAS で調べるノードの数と、1つの物の BLAS で調べるノードの数の上限（動く物は小さいので少なくしている）
#define RT_MAX_TLAS_NODE_VISITS 64
#define RT_MAX_BLAS_NODE_VISITS 96
// 当たらなかったときの距離
#define RT_NO_HIT 3.0e38f
// 光線が三角形とほぼ平行（行列式がこれより小さい）なら当たらないとする
#define RT_PARALLEL_EPSILON 1.0e-7f
// 光線を出した面そのものに当たらないよう、これより近い当たりは捨てる
#define RT_MIN_HIT_DISTANCE 0.05f
// 光線の向きの成分が0のとき、逆数が無限大にならないようにする小さな値
#define RT_DIRECTION_EPSILON 1.0e-8f
#define RT_INVALID_TRIANGLE 0xffffffffu
#define RT_INVALID_INSTANCE 0xffffffffu
// 材質の印（光る色の w）がこれより大きければ、1段目のその三角形を隠す
#define RT_HIDDEN_SURFACE_THRESHOLD 0.5f
// 頂点の色を 8ビットから 0〜1 に戻す
#define RT_COLOR_SCALE (1.0f / 255.0f)

// 当たった三角形の情報（呼ぶ側が照らして色を決める）
struct RtSurfaceHit
{
    float Distance;
    float3 Normal;
    float3 Albedo;
    float3 Emission;
    bool Weathering;
};

// 光線の当たり：距離、三角形の番号、2段目の物の番号（1段目なら RT_INVALID_INSTANCE）
struct RtHit
{
    float Distance;
    uint Triangle;
    uint Instance;
};

// BVH が使えるか（CPU が t20 にノードを設定しているか）
bool IsRayTracingAvailable()
{
    uint count;
    uint stride;
    g_RtNodes.GetDimensions(count, stride);
    return count > 0;
}

// 2段目に動いている物があるか（CPU は、動いている物がないフレームでは TLAS を外している）
bool IsRtDynamicAvailable()
{
    uint count;
    uint stride;
    g_RtTlasNodes.GetDimensions(count, stride);
    return count > 0;
}

// 1段目の三角形を、動いた物の古い位置の写しとして隠しているか
bool IsRtSurfaceHidden(uint surface)
{
    return g_RtSurfaces[surface * 2 + 1].w > RT_HIDDEN_SURFACE_THRESHOLD;
}

// 向きの成分が0にならないようにしてから、逆数を求めている
float3 GetRtInverseDirection(float3 direction)
{
    const float3 safeDirection = float3(
        abs(direction.x) > RT_DIRECTION_EPSILON ? direction.x : RT_DIRECTION_EPSILON,
        abs(direction.y) > RT_DIRECTION_EPSILON ? direction.y : RT_DIRECTION_EPSILON,
        abs(direction.z) > RT_DIRECTION_EPSILON ? direction.z : RT_DIRECTION_EPSILON);
    return 1.0f / safeDirection;
}

// スラブ法：x・y・z の3組の平行な面の間に光線が入る距離と出る距離を求め、全部の「入る」が全部の「出る」より前なら当たり。
// 当たれば入る距離（光線の始点が箱の中なら0）、当たらなければ RT_NO_HIT を返す
float IntersectRtBounds(float3 origin, float3 inverseDirection, float3 boundsMin, float3 boundsMax, float maxDistance)
{
    const float3 toMin = (boundsMin - origin) * inverseDirection;
    const float3 toMax = (boundsMax - origin) * inverseDirection;
    const float3 entry = min(toMin, toMax);
    const float3 exit = max(toMin, toMax);
    const float entryDistance = max(max(entry.x, entry.y), max(entry.z, 0.0f));
    const float exitDistance = min(min(exit.x, exit.y), min(exit.z, maxDistance));
    return entryDistance <= exitDistance ? entryDistance : RT_NO_HIT;
}

// Möller–Trumbore：三角形の面の上の位置 u・v と、光線の距離 t を一度に求め、当たれば t、当たらなければ RT_NO_HIT を返す
float IntersectRtTriangle(float3 origin, float3 direction, RtTriangle rtTriangle)
{
    const float3 p = cross(direction, rtTriangle.Edge2);
    const float determinant = dot(rtTriangle.Edge1, p);
    if (abs(determinant) < RT_PARALLEL_EPSILON)
    {
        return RT_NO_HIT;
    }
    const float inverseDeterminant = 1.0f / determinant;
    const float3 fromVertex = origin - rtTriangle.V0;
    const float u = dot(fromVertex, p) * inverseDeterminant;
    const float3 q = cross(fromVertex, rtTriangle.Edge1);
    const float v = dot(direction, q) * inverseDeterminant;
    const float t = dot(rtTriangle.Edge2, q) * inverseDeterminant;
    return u >= 0.0f && v >= 0.0f && u + v <= 1.0f && t > RT_MIN_HIT_DISTANCE ? t : RT_NO_HIT;
}

// 木（1段目の大きな木、または BLAS）を root からたどり、hitDistance より近い一番近い三角形を探している。
// 見つかれば hitDistance と hitTriangle を書き換える。skipHidden なら、隠す印の付いた三角形（1段目の古い写し）を飛ばす。
// 内側のノードでは、左右の子の箱を調べ、近い方へ進み、遠い方をスタックに積む（近い当たりが先に見つかると、遠い箱は調べずに済む）
void TraceRtTreeClosest(StructuredBuffer<RtNode> nodes, StructuredBuffer<RtTriangle> triangles, uint root,
    float3 origin, float3 direction, bool skipHidden, uint maxVisits, inout float hitDistance, inout uint hitTriangle)
{
    const float3 inverseDirection = GetRtInverseDirection(direction);
    const RtNode rootNode = nodes[root];
    if (IntersectRtBounds(origin, inverseDirection, rootNode.BoundsMin, rootNode.BoundsMax, hitDistance) >= RT_NO_HIT)
    {
        return;
    }

    uint stack[RT_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = root;
    [loop]
    for (uint visit = 0; visit < maxVisits; ++visit)
    {
        const RtNode node = nodes[nodeIndex];
        if (node.Count > 0)
        {
            // 葉：入っている三角形を全部調べる
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const uint triangleIndex = node.LeftOrFirst + index;
                const RtTriangle rtTriangle = triangles[triangleIndex];
                const float t = IntersectRtTriangle(origin, direction, rtTriangle);
                if (t < hitDistance && !(skipHidden && IsRtSurfaceHidden(rtTriangle.Surface)))
                {
                    hitDistance = t;
                    hitTriangle = triangleIndex;
                }
            }
            if (stackSize == 0)
            {
                break;
            }
            nodeIndex = stack[--stackSize];
            continue;
        }

        // 内側のノード：左右の子の箱を、今の一番近い当たりまでの距離で調べる
        uint nearIndex = node.LeftOrFirst;
        uint farIndex = node.LeftOrFirst + 1;
        const RtNode leftNode = nodes[nearIndex];
        const RtNode rightNode = nodes[farIndex];
        float nearDistance = IntersectRtBounds(origin, inverseDirection, leftNode.BoundsMin, leftNode.BoundsMax, hitDistance);
        float farDistance = IntersectRtBounds(origin, inverseDirection, rightNode.BoundsMin, rightNode.BoundsMax, hitDistance);
        if (nearDistance > farDistance)
        {
            const float swapDistance = nearDistance;
            nearDistance = farDistance;
            farDistance = swapDistance;
            const uint swapIndex = nearIndex;
            nearIndex = farIndex;
            farIndex = swapIndex;
        }
        if (nearDistance >= RT_NO_HIT)
        {
            // どちらの子にも当たらない
            if (stackSize == 0)
            {
                break;
            }
            nodeIndex = stack[--stackSize];
            continue;
        }
        nodeIndex = nearIndex;
        if (farDistance < RT_NO_HIT && stackSize < RT_STACK_SIZE)
        {
            stack[stackSize++] = farIndex;
        }
    }
}

// 影の光線用：木を root からたどり、maxDistance までに、どれか1つの三角形に当たるかだけを調べる（一番近い当たりは探さない）。
// 1つ見つけた所でやめ、近い子から調べる並べ替えもしないので、TraceRtTreeClosest より軽い。
// 調べるノードの数の上限を超えたら「当たらなかった」（照らされている）とする（影が欠けても、真っ黒な誤りにはならないように）
bool TraceRtTreeAny(StructuredBuffer<RtNode> nodes, StructuredBuffer<RtTriangle> triangles, uint root,
    float3 origin, float3 direction, float maxDistance, bool skipHidden, uint maxVisits)
{
    const float3 inverseDirection = GetRtInverseDirection(direction);
    uint stack[RT_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = root;
    [loop]
    for (uint visit = 0; visit < maxVisits; ++visit)
    {
        const RtNode node = nodes[nodeIndex];
        bool descend = IntersectRtBounds(origin, inverseDirection, node.BoundsMin, node.BoundsMax, maxDistance) < RT_NO_HIT;
        if (descend && node.Count > 0)
        {
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const RtTriangle rtTriangle = triangles[node.LeftOrFirst + index];
                if (IntersectRtTriangle(origin, direction, rtTriangle) < maxDistance &&
                    !(skipHidden && IsRtSurfaceHidden(rtTriangle.Surface)))
                {
                    return true;
                }
            }
            descend = false;
        }
        if (descend)
        {
            // 内側のノード：左の子へ進み、右の子をあとで調べる
            nodeIndex = node.LeftOrFirst;
            if (stackSize < RT_STACK_SIZE)
            {
                stack[stackSize++] = node.LeftOrFirst + 1;
            }
            continue;
        }
        if (stackSize == 0)
        {
            break;
        }
        nodeIndex = stack[--stackSize];
    }
    return false;
}

// 光線をワールドから物の座標へ変えている（向きは正規化しないので、距離 t の目盛りはワールドの光線と同じ）
void TransformRtRay(RtInstance instance, float3 origin, float3 direction, out float3 localOrigin, out float3 localDirection)
{
    localOrigin = float3(
        dot(instance.WorldToObject0.xyz, origin) + instance.WorldToObject0.w,
        dot(instance.WorldToObject1.xyz, origin) + instance.WorldToObject1.w,
        dot(instance.WorldToObject2.xyz, origin) + instance.WorldToObject2.w);
    localDirection = float3(
        dot(instance.WorldToObject0.xyz, direction),
        dot(instance.WorldToObject1.xyz, direction),
        dot(instance.WorldToObject2.xyz, direction));
}

// 2段目：TLAS をたどり、箱に当たった物ごとに、光線を物の座標へ変えて BLAS をたどっている。hit より近い当たりがあれば書き換える
void TraceRtInstancesClosest(float3 origin, float3 direction, inout RtHit hit)
{
    const float3 inverseDirection = GetRtInverseDirection(direction);
    uint stack[RT_TLAS_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = 0;
    [loop]
    for (uint visit = 0; visit < RT_MAX_TLAS_NODE_VISITS; ++visit)
    {
        const RtNode node = g_RtTlasNodes[nodeIndex];
        bool descend = IntersectRtBounds(origin, inverseDirection, node.BoundsMin, node.BoundsMax, hit.Distance) < RT_NO_HIT;
        if (descend && node.Count > 0)
        {
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const uint instanceIndex = node.LeftOrFirst + index;
                const RtInstance instance = g_RtInstances[instanceIndex];
                float3 localOrigin;
                float3 localDirection;
                TransformRtRay(instance, origin, direction, localOrigin, localDirection);
                uint localTriangle = RT_INVALID_TRIANGLE;
                float localDistance = hit.Distance;
                TraceRtTreeClosest(g_RtBlasNodes, g_RtBlasTriangles, instance.BlasRoot, localOrigin, localDirection,
                    false, RT_MAX_BLAS_NODE_VISITS, localDistance, localTriangle);
                if (localTriangle != RT_INVALID_TRIANGLE)
                {
                    hit.Distance = localDistance;
                    hit.Triangle = localTriangle;
                    hit.Instance = instanceIndex;
                }
            }
            descend = false;
        }
        if (descend)
        {
            nodeIndex = node.LeftOrFirst;
            if (stackSize < RT_TLAS_STACK_SIZE)
            {
                stack[stackSize++] = node.LeftOrFirst + 1;
            }
            continue;
        }
        if (stackSize == 0)
        {
            break;
        }
        nodeIndex = stack[--stackSize];
    }
}

// 2段目の影の光線：箱に当たった物の BLAS のどれかに当たるか
bool TraceRtInstancesAny(float3 origin, float3 direction, float maxDistance)
{
    const float3 inverseDirection = GetRtInverseDirection(direction);
    uint stack[RT_TLAS_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = 0;
    [loop]
    for (uint visit = 0; visit < RT_MAX_TLAS_NODE_VISITS; ++visit)
    {
        const RtNode node = g_RtTlasNodes[nodeIndex];
        bool descend = IntersectRtBounds(origin, inverseDirection, node.BoundsMin, node.BoundsMax, maxDistance) < RT_NO_HIT;
        if (descend && node.Count > 0)
        {
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const RtInstance instance = g_RtInstances[node.LeftOrFirst + index];
                float3 localOrigin;
                float3 localDirection;
                TransformRtRay(instance, origin, direction, localOrigin, localDirection);
                if (TraceRtTreeAny(g_RtBlasNodes, g_RtBlasTriangles, instance.BlasRoot, localOrigin, localDirection,
                    maxDistance, false, RT_MAX_BLAS_NODE_VISITS))
                {
                    return true;
                }
            }
            descend = false;
        }
        if (descend)
        {
            nodeIndex = node.LeftOrFirst;
            if (stackSize < RT_TLAS_STACK_SIZE)
            {
                stack[stackSize++] = node.LeftOrFirst + 1;
            }
            continue;
        }
        if (stackSize == 0)
        {
            break;
        }
        nodeIndex = stack[--stackSize];
    }
    return false;
}

// 場面全体（1段目と2段目）で、光線が maxDistance までに当たる一番近い三角形を探している
bool TraceRtScene(float3 origin, float3 direction, float maxDistance, out RtHit hit)
{
    hit.Distance = maxDistance;
    hit.Triangle = RT_INVALID_TRIANGLE;
    hit.Instance = RT_INVALID_INSTANCE;
    TraceRtTreeClosest(g_RtNodes, g_RtTriangles, 0, origin, direction, true, RT_MAX_NODE_VISITS, hit.Distance, hit.Triangle);
    [branch]
    if (IsRtDynamicAvailable())
    {
        TraceRtInstancesClosest(origin, direction, hit);
    }
    return hit.Triangle != RT_INVALID_TRIANGLE;
}

// 場面全体の影の光線：1段目、2段目の順に、どれか1つに当たるか
bool TraceRtSceneAny(float3 origin, float3 direction, float maxDistance)
{
    if (TraceRtTreeAny(g_RtNodes, g_RtTriangles, 0, origin, direction, maxDistance, true, RT_MAX_SHADOW_NODE_VISITS))
    {
        return true;
    }
    [branch]
    if (IsRtDynamicAvailable())
    {
        return TraceRtInstancesAny(origin, direction, maxDistance);
    }
    return false;
}

// 当たった三角形の材質（色 = 材質の色 × 頂点の色、光る色、壁の模様の印）を読んでいる
void ReadRtSurface(uint surface, uint packedColor, inout RtSurfaceHit hit)
{
    const float4 surfaceColor = g_RtSurfaces[surface * 2];
    const float4 surfaceEmission = g_RtSurfaces[surface * 2 + 1];
    const float3 vertexColor = float3(
        packedColor & 0xffu,
        (packedColor >> 8) & 0xffu,
        (packedColor >> 16) & 0xffu) * RT_COLOR_SCALE;
    hit.Albedo = surfaceColor.rgb * vertexColor;
    hit.Emission = surfaceEmission.rgb;
    hit.Weathering = surfaceColor.w > 0.5f;
}

// 当たった三角形の向き（光線の来た側を向ける）・色・光る色を読んでいる。
// 2段目の三角形は物の座標なので、面の向きをワールドへ戻している（面の向きは、ワールドから物の座標への行列の転置で戻る）
RtSurfaceHit GetRtSceneSurfaceHit(RtHit sceneHit, float3 direction)
{
    RtSurfaceHit hit = (RtSurfaceHit)0;
    hit.Distance = sceneHit.Distance;
    float3 normal;
    if (sceneHit.Instance == RT_INVALID_INSTANCE)
    {
        const RtTriangle rtTriangle = g_RtTriangles[sceneHit.Triangle];
        normal = normalize(cross(rtTriangle.Edge1, rtTriangle.Edge2));
        ReadRtSurface(rtTriangle.Surface, rtTriangle.PackedColor, hit);
    }
    else
    {
        const RtTriangle rtTriangle = g_RtBlasTriangles[sceneHit.Triangle];
        const RtInstance instance = g_RtInstances[sceneHit.Instance];
        const float3 localNormal = cross(rtTriangle.Edge1, rtTriangle.Edge2);
        normal = normalize(instance.WorldToObject0.xyz * localNormal.x + instance.WorldToObject1.xyz * localNormal.y +
            instance.WorldToObject2.xyz * localNormal.z);
        ReadRtSurface(instance.SurfaceBase + rtTriangle.Surface, rtTriangle.PackedColor, hit);
    }
    hit.Normal = dot(normal, direction) > 0.0f ? -normal : normal;
    return hit;
}

#endif
