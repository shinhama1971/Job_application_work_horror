// ============================================================================
// シェーダーの部品: 壁のコンクリート・鉄・木・塗装に、画像の法線マップ（細かい凹凸）・くぼみ・粗さ・色の濃淡を貼っている。
// 画像はワールドの位置から3方向（x・y・z の軸）に投影して貼る（トライプラナー）。モデルに UV がなくても、どの向きの面にも
// 同じ大きさで貼れて、伸びない。litTexturePS.hlsl が、計算で作った汚れと古さの凹凸の後に重ねている。
//
// ・画像は tools/generate_surface_textures.py が作り、SurfaceTextures.cpp が t28（法線と高さ）・t29（くぼみ・粗さ・色・錆）に設定する。
// ・3方向の法線は「ホワイトアウト」の混ぜ方で、元の法線（計算の凹凸を付けた後）と合わせている。
//   面の向きで投影の左右が逆になる所は、画像の u と法線の x を一緒に反転して、凹凸の光の当たり方が逆にならないようにしている。
// ・遠くでは縮小画像（ミップ）の法線が平均されて短くなる。その短くなった分だけ粗さを上げ（Toksvig の方法）、
//   遠くの壁で細かい光の点がちらつかないようにしている。
// ============================================================================

#ifndef SIGNAL_LOST_SURFACE_TEXTURES_HLSLI
#define SIGNAL_LOST_SURFACE_TEXTURES_HLSLI

#include "common.hlsl"
#include "samplerState.hlsli"

Texture2DArray<float4> g_SurfaceNormal : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_SURFACE_NORMAL_TEXTURE_SLOT));
Texture2DArray<float4> g_SurfaceMask : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_SURFACE_MASK_TEXTURE_SLOT));

// 配列の段（SurfaceTextures.cpp の LayerNames と同じ並び）
static const float SURFACE_LAYER_CONCRETE = 0.0f;
static const float SURFACE_LAYER_METAL = 1.0f;
static const float SURFACE_LAYER_WOOD = 2.0f;
static const float SURFACE_LAYER_PAINT = 3.0f;

// 画像1枚が覆う大きさ（ワールドの単位。1 = 約5cm）。コンクリートは約2m、鉄・木・塗装は約1m 四方
static const float CONCRETE_TILE_SIZE = 40.0f;
static const float METAL_TILE_SIZE = 20.0f;
static const float WOOD_TILE_SIZE = 20.0f;
static const float PAINT_TILE_SIZE = 20.0f;
// 3方向の混ぜ方の鋭さ（大きいほど、面の向きに一番近い1方向だけになる。箱の壁はほぼ1方向、丸い管は斜めの所で混ざる）
static const float SURFACE_TRIPLANAR_SHARPNESS = 8.0f;
// この重さより小さい方向は読まない（壁のような平らな面では、画像を1方向ぶんしか読まずに済む）
static const float SURFACE_TRIPLANAR_MIN_WEIGHT = 0.01f;
// 遠くで平均されて短くなった法線から、粗さを足す強さ（Toksvig）
static const float SURFACE_TOKSVIG_STRENGTH = 0.6f;

// litTexturePS が重ねるときの強さ：法線の傾き（コンクリート、錆のない鉄、錆びた鉄）、色の濃淡、くぼみの暗さ、粗さの増減の幅
static const float CONCRETE_DETAIL_NORMAL = 1.4f;
static const float METAL_DETAIL_BARE_NORMAL = 0.8f;
static const float METAL_DETAIL_RUSTED_NORMAL = 1.6f;
static const float WOOD_DETAIL_NORMAL = 1.0f;
static const float PAINT_DETAIL_NORMAL = 0.9f;
static const float SURFACE_ALBEDO_BLEND = 1.0f;
static const float SURFACE_CAVITY_BLEND = 0.6f;
static const float SURFACE_ROUGHNESS_RANGE = 0.6f;

// 画像から読んだ、その画素の表面の細部
struct SurfaceDetailSample
{
    float3 normal;        // 凹凸を付けたワールドの法線
    float cavity;         // くぼみの暗さ（1 = 開けた所、小さいほど穴の奥）
    float roughnessDelta; // 粗さの増減（0 で変えない）
    float albedoScale;    // 色に掛ける値（1 で変えない）
    float rust;           // 錆の細かいまだら（0〜1。鉄だけ）
    float normalVariance; // 遠くで平均された法線のばらつき（粗さに足す）
};

// 貼る画像の段・画像1枚の大きさ・強さ（b7 の材質ごとの強さ。0 なら貼らない）・法線の傾きの倍率
struct SurfaceDetailChoice
{
    float layer;
    float tileSize;
    float strength;
    float normalScale;
};

// マテリアルの SurfaceKind（SIGNAL_LOST_SURFACE_KIND_*）から、貼る画像を選んでいる。
// 自動（0）なら、金属は鉄、建物の壁と天井はコンクリート、ほかは貼らない
SurfaceDetailChoice ChooseSurfaceDetail(float surfaceKind, bool isMetal, bool isBuilding)
{
    int kind = (int)(surfaceKind + 0.5f);
    if (kind == SIGNAL_LOST_SURFACE_KIND_AUTO)
    {
        kind = isMetal ? SIGNAL_LOST_SURFACE_KIND_METAL
            : (isBuilding ? SIGNAL_LOST_SURFACE_KIND_CONCRETE : SIGNAL_LOST_SURFACE_KIND_NONE);
    }
    SurfaceDetailChoice choice;
    choice.layer = SURFACE_LAYER_CONCRETE;
    choice.tileSize = CONCRETE_TILE_SIZE;
    choice.strength = 0.0f;
    choice.normalScale = CONCRETE_DETAIL_NORMAL;
    if (kind == SIGNAL_LOST_SURFACE_KIND_CONCRETE)
    {
        choice.strength = ConcreteDetailStrength;
    }
    else if (kind == SIGNAL_LOST_SURFACE_KIND_METAL)
    {
        choice.layer = SURFACE_LAYER_METAL;
        choice.tileSize = METAL_TILE_SIZE;
        choice.strength = MetalDetailStrength;
    }
    else if (kind == SIGNAL_LOST_SURFACE_KIND_WOOD)
    {
        choice.layer = SURFACE_LAYER_WOOD;
        choice.tileSize = WOOD_TILE_SIZE;
        choice.strength = WoodDetailStrength;
        choice.normalScale = WOOD_DETAIL_NORMAL;
    }
    else if (kind == SIGNAL_LOST_SURFACE_KIND_PAINT)
    {
        choice.layer = SURFACE_LAYER_PAINT;
        choice.tileSize = PAINT_TILE_SIZE;
        choice.strength = PaintDetailStrength;
        choice.normalScale = PAINT_DETAIL_NORMAL;
    }
    return choice;
}

// 1方向ぶんの画像を読んでいる（勾配は分岐の外で求めた物を渡す。分岐の中で画素の微分が取れなくなるため）
void SampleSurfacePlane(float2 uv, float2 uvDx, float2 uvDy, float layer, out float4 normalHeight, out float4 mask)
{
    normalHeight = g_SurfaceNormal.SampleGrad(g_SamplerState, float3(uv, layer), uvDx, uvDy);
    mask = g_SurfaceMask.SampleGrad(g_SamplerState, float3(uv, layer), uvDx, uvDy);
}

// worldPosition・geometryNormal は貼る位置と面の向き（膨らむ壁は膨らむ前の面）、baseNormal は計算の凹凸を付けた後の法線、
// layer は SURFACE_LAYER_*、tileSize は画像1枚の大きさ、strength は凹凸の強さ（0 で平ら）
SurfaceDetailSample SampleSurfaceDetail(float3 worldPosition, float3 geometryNormal, float3 baseNormal,
    float layer, float tileSize, float strength)
{
    const float3 n = normalize(geometryNormal);
    float3 weights = pow(abs(n), SURFACE_TRIPLANAR_SHARPNESS);
    weights /= max(weights.x + weights.y + weights.z, 1e-5f);
    // 面の向きの符号（0 のときは +1）。裏向きの面で画像が左右反転するのを直すのに使う
    const float3 axisSign = step(0.0f, n) * 2.0f - 1.0f;

    const float3 p = worldPosition / tileSize;
    // 画像の v はワールドの上向き（y）に合わせている（画像の行が増える向き = 法線マップの y の正の向き）
    float2 uvX = p.zy;
    float2 uvY = p.xz;
    float2 uvZ = p.xy;
    uvX.x *= axisSign.x;
    uvY.x *= axisSign.y;
    uvZ.x *= -axisSign.z;

    // 画面の上での uv の変化（ミップと異方性フィルタの選び方に使う）
    const float2 uvXDx = ddx(uvX), uvXDy = ddy(uvX);
    const float2 uvYDx = ddx(uvY), uvYDy = ddy(uvY);
    const float2 uvZDx = ddx(uvZ), uvZDy = ddy(uvZ);

    float4 normalX = float4(0.5f, 0.5f, 1.0f, 0.5f), normalY = normalX, normalZ = normalX;
    float4 maskX = float4(1.0f, 0.5f, 0.5f, 0.0f), maskY = maskX, maskZ = maskX;
    [branch] if (weights.x > SURFACE_TRIPLANAR_MIN_WEIGHT) SampleSurfacePlane(uvX, uvXDx, uvXDy, layer, normalX, maskX);
    [branch] if (weights.y > SURFACE_TRIPLANAR_MIN_WEIGHT) SampleSurfacePlane(uvY, uvYDx, uvYDy, layer, normalY, maskY);
    [branch] if (weights.z > SURFACE_TRIPLANAR_MIN_WEIGHT) SampleSurfacePlane(uvZ, uvZDx, uvZDy, layer, normalZ, maskZ);

    // 画像の法線（0〜1 に詰めた値）を -1〜1 に戻し、平均されて短くなった長さを覚えてから、凹凸の強さを掛けている
    float3 tnX = normalX.xyz * 2.0f - 1.0f;
    float3 tnY = normalY.xyz * 2.0f - 1.0f;
    float3 tnZ = normalZ.xyz * 2.0f - 1.0f;
    const float averageLength = length(tnX) * weights.x + length(tnY) * weights.y + length(tnZ) * weights.z;
    tnX.xy *= strength;
    tnY.xy *= strength;
    tnZ.xy *= strength;
    tnX.x *= axisSign.x;
    tnY.x *= axisSign.y;
    tnZ.x *= -axisSign.z;

    // ホワイトアウトの混ぜ方：画像の傾きを元の法線の傾きに足し、上向きの成分は掛け合わせている。
    // 3方向とも、画像の (x, y, 上) をワールドの軸へ並べ替えてから、重みで混ぜている
    const float3 b = normalize(baseNormal);
    tnX = float3(tnX.xy + b.zy, abs(tnX.z) * b.x);
    tnY = float3(tnY.xy + b.xz, abs(tnY.z) * b.y);
    tnZ = float3(tnZ.xy + b.xy, abs(tnZ.z) * b.z);

    SurfaceDetailSample result;
    result.normal = normalize(tnX.zyx * weights.x + tnY.xzy * weights.y + tnZ.xyz * weights.z);

    const float4 mask = maskX * weights.x + maskY * weights.y + maskZ * weights.z;
    result.cavity = mask.r;
    result.roughnessDelta = mask.g - 0.5f;
    result.albedoScale = mask.b * 2.0f;
    result.rust = mask.a;
    // Toksvig：法線の長さが 1 より短いほど、その画素の中で向きがばらついている
    const float clampedLength = clamp(averageLength, 0.05f, 1.0f);
    result.normalVariance = (1.0f - clampedLength) / clampedLength * SURFACE_TOKSVIG_STRENGTH * saturate(strength);
    return result;
}

// 粗さに、遠くで平均された法線のばらつきを足している（二乗で足して、粗さの見た目の増え方をなめらかにしている）
float AddSurfaceVarianceToRoughness(float roughness, float variance)
{
    return sqrt(saturate(roughness * roughness + variance));
}

#endif
