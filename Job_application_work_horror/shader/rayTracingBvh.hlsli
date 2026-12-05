// ============================================================================
// ファイルの役割: 反射のレイトレーシング。CPU（RayTracingScene）が作った BVH をたどり、光線が当たる一番近い三角形を探す。
// 主な技術: スタックを使った BVH のたどり方（近い子から先に調べる）、スラブ法による光線と箱の判定、
//           Möller–Trumbore の光線と三角形の判定
//
// ・DirectX 12 の DXR では、この「BVH をたどって三角形に当てる」処理を GPU の専用の回路（RT コア）がやる。
//   DirectX 11 にはないので、同じことをピクセルシェーダーで書いている。
// ・BVH がまだない（作っている途中・使わない設定）ときはノードの数が 0 になり、呼ぶ側は部屋の形の反射に戻る。
// ============================================================================

#ifndef SIGNAL_LOST_RAY_TRACING_BVH_HLSLI
#define SIGNAL_LOST_RAY_TRACING_BVH_HLSLI
#include "renderingConfig.hlsli"

// RayTracingScene::GpuNode と同じ並び。Count が 0 なら内側のノード（LeftOrFirst = 左の子。右の子はその次）、
// 1以上なら葉（LeftOrFirst = 最初の三角形）
struct RtNode
{
    float3 BoundsMin;
    uint LeftOrFirst;
    float3 BoundsMax;
    uint Count;
};

// RayTracingScene::GpuTriangle と同じ並び。1つ目の頂点と2辺、材質の番号、頂点の色（RGBA 8ビットずつ）
struct RtTriangle
{
    float3 V0;
    uint Surface;
    float3 Edge1;
    uint PackedColor;
    float3 Edge2;
    uint Padding;
};

StructuredBuffer<RtNode> g_RtNodes : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_NODES_SLOT));
StructuredBuffer<RtTriangle> g_RtTriangles : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_TRIANGLES_SLOT));
// 材質の番号ごとに2つ：色（rgb、w = 1 なら建物の壁の模様を付ける）と、光る色（rgb）
StructuredBuffer<float4> g_RtSurfaces : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_RT_SURFACES_SLOT));

// あとで調べる子のノードを積むスタックの大きさ（木の深さより大きければよい。SAH の木は30段ほど）
#define RT_STACK_SIZE 32
// 1本の光線で調べるノードの数の上限（GPU の時間が場面によって跳ね上がらないように。超えたら、それまでの一番近い当たりを使う）
#define RT_MAX_NODE_VISITS 256
// 影の光線で調べるノードの数の上限（影の光線は1つの当たりで済むので、反射の光線より少なくしている）
#define RT_MAX_SHADOW_NODE_VISITS 160
// 当たらなかったときの距離
#define RT_NO_HIT 3.0e38f
// 光線が三角形とほぼ平行（行列式がこれより小さい）なら当たらないとする
#define RT_PARALLEL_EPSILON 1.0e-7f
// 光線を出した面そのものに当たらないよう、これより近い当たりは捨てる
#define RT_MIN_HIT_DISTANCE 0.05f
// 光線の向きの成分が0のとき、逆数が無限大にならないようにする小さな値
#define RT_DIRECTION_EPSILON 1.0e-8f
#define RT_INVALID_TRIANGLE 0xffffffffu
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

// BVH が使えるか（CPU が t20 にノードを設定しているか）
bool IsRayTracingAvailable()
{
    uint count;
    uint stride;
    g_RtNodes.GetDimensions(count, stride);
    return count > 0;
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

// BVH をたどり、光線が maxDistance までに当たる一番近い三角形を探している。
// 内側のノードでは、左右の子の箱を調べ、近い方へ進み、遠い方をスタックに積む（近い当たりが先に見つかると、遠い箱は調べずに済む）
bool TraceRtClosest(float3 origin, float3 direction, float maxDistance, out float hitDistance, out uint hitTriangle)
{
    hitDistance = maxDistance;
    hitTriangle = RT_INVALID_TRIANGLE;
    const float3 safeDirection = float3(
        abs(direction.x) > RT_DIRECTION_EPSILON ? direction.x : RT_DIRECTION_EPSILON,
        abs(direction.y) > RT_DIRECTION_EPSILON ? direction.y : RT_DIRECTION_EPSILON,
        abs(direction.z) > RT_DIRECTION_EPSILON ? direction.z : RT_DIRECTION_EPSILON);
    const float3 inverseDirection = 1.0f / safeDirection;

    const RtNode root = g_RtNodes[0];
    if (IntersectRtBounds(origin, inverseDirection, root.BoundsMin, root.BoundsMax, hitDistance) >= RT_NO_HIT)
    {
        return false;
    }

    uint stack[RT_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = 0;
    [loop]
    for (uint visit = 0; visit < RT_MAX_NODE_VISITS; ++visit)
    {
        const RtNode node = g_RtNodes[nodeIndex];
        if (node.Count > 0)
        {
            // 葉：入っている三角形を全部調べる（Möller–Trumbore。三角形の面の上の位置 u・v と、光線の距離 t を一度に求める）
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const uint triangleIndex = node.LeftOrFirst + index;
                const RtTriangle rtTriangle = g_RtTriangles[triangleIndex];
                const float3 p = cross(direction, rtTriangle.Edge2);
                const float determinant = dot(rtTriangle.Edge1, p);
                if (abs(determinant) < RT_PARALLEL_EPSILON)
                {
                    continue;
                }
                const float inverseDeterminant = 1.0f / determinant;
                const float3 fromVertex = origin - rtTriangle.V0;
                const float u = dot(fromVertex, p) * inverseDeterminant;
                const float3 q = cross(fromVertex, rtTriangle.Edge1);
                const float v = dot(direction, q) * inverseDeterminant;
                const float t = dot(rtTriangle.Edge2, q) * inverseDeterminant;
                if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && t > RT_MIN_HIT_DISTANCE && t < hitDistance)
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
        const RtNode leftNode = g_RtNodes[nearIndex];
        const RtNode rightNode = g_RtNodes[farIndex];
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
    return hitTriangle != RT_INVALID_TRIANGLE;
}

// 影の光線：光線が maxDistance までに、どれか1つの三角形に当たるかだけを調べる（一番近い当たりは探さない）。
// 1つ見つけた所でやめ、近い子から調べる並べ替えもしないので、TraceRtClosest より軽い。
// 調べるノードの数の上限を超えたら「当たらなかった」（照らされている）とする（影が欠けても、真っ黒な誤りにはならないように）
bool TraceRtAny(float3 origin, float3 direction, float maxDistance)
{
    const float3 safeDirection = float3(
        abs(direction.x) > RT_DIRECTION_EPSILON ? direction.x : RT_DIRECTION_EPSILON,
        abs(direction.y) > RT_DIRECTION_EPSILON ? direction.y : RT_DIRECTION_EPSILON,
        abs(direction.z) > RT_DIRECTION_EPSILON ? direction.z : RT_DIRECTION_EPSILON);
    const float3 inverseDirection = 1.0f / safeDirection;

    uint stack[RT_STACK_SIZE];
    uint stackSize = 0;
    uint nodeIndex = 0;
    [loop]
    for (uint visit = 0; visit < RT_MAX_SHADOW_NODE_VISITS; ++visit)
    {
        const RtNode node = g_RtNodes[nodeIndex];
        bool descend = IntersectRtBounds(origin, inverseDirection, node.BoundsMin, node.BoundsMax, maxDistance) < RT_NO_HIT;
        if (descend && node.Count > 0)
        {
            [loop]
            for (uint index = 0; index < node.Count; ++index)
            {
                const RtTriangle rtTriangle = g_RtTriangles[node.LeftOrFirst + index];
                const float3 p = cross(direction, rtTriangle.Edge2);
                const float determinant = dot(rtTriangle.Edge1, p);
                if (abs(determinant) < RT_PARALLEL_EPSILON)
                {
                    continue;
                }
                const float inverseDeterminant = 1.0f / determinant;
                const float3 fromVertex = origin - rtTriangle.V0;
                const float u = dot(fromVertex, p) * inverseDeterminant;
                const float3 q = cross(fromVertex, rtTriangle.Edge1);
                const float v = dot(direction, q) * inverseDeterminant;
                const float t = dot(rtTriangle.Edge2, q) * inverseDeterminant;
                if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && t > RT_MIN_HIT_DISTANCE && t < maxDistance)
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

// 当たった三角形の向き（光線の来た側を向ける）・色（材質の色 × 頂点の色）・光る色を読んでいる
RtSurfaceHit GetRtSurfaceHit(uint triangleIndex, float hitDistance, float3 direction)
{
    const RtTriangle rtTriangle = g_RtTriangles[triangleIndex];
    RtSurfaceHit hit;
    hit.Distance = hitDistance;
    float3 normal = normalize(cross(rtTriangle.Edge1, rtTriangle.Edge2));
    hit.Normal = dot(normal, direction) > 0.0f ? -normal : normal;
    const float4 surfaceColor = g_RtSurfaces[rtTriangle.Surface * 2];
    const float4 surfaceEmission = g_RtSurfaces[rtTriangle.Surface * 2 + 1];
    const float3 vertexColor = float3(
        rtTriangle.PackedColor & 0xffu,
        (rtTriangle.PackedColor >> 8) & 0xffu,
        (rtTriangle.PackedColor >> 16) & 0xffu) * RT_COLOR_SCALE;
    hit.Albedo = surfaceColor.rgb * vertexColor;
    hit.Emission = surfaceEmission.rgb;
    hit.Weathering = surfaceColor.w > 0.5f;
    return hit;
}

#endif
