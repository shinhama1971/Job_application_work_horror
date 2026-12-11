// ============================================================================
// シェーダーの部品: 濡れた床（wetFloorPS.hlsl）の入力。床のテクスチャとサンプラー、濡れた床の定数バッファ（b10）、
// 定数の印を見るしきい値、水面の細かさの値、頂点シェーダーから受け取る値（LIT_PS_IN）、水滴の輪とノイズの乱数。
// ・床のシェーダーと、その部品（puddleReflection.hlsli・wetFloorStages.hlsli・waterDrips.hlsli など）の両方から読み込む。部品のファイルだけを開いたときも
//   Visual Studio の IntelliSense が名前を見つけられるよう、wetFloorPS.hlsl の先頭から移した。
// ============================================================================

#ifndef SIGNAL_LOST_WET_FLOOR_INPUTS_HLSLI
#define SIGNAL_LOST_WET_FLOOR_INPUTS_HLSLI
#include "renderingConfig.hlsli"

// 床のテクスチャ（t0）とサンプラー（s0）
Texture2D g_Texture : register(t0);
#include "samplerState.hlsli"

// Ground.cppのWetFloorBufferと同じ並び（b10）。経過時間、波紋の強さ、反射の強さ、水面の細かさ
// 濡れた足跡の最大数（WetFootprints::MaxCount と同じ）
#define FOOTPRINT_COUNT SIGNAL_LOST_FOOTPRINT_COUNT
// 天井の雨漏りの最大数（WaterEffectSystem::MaxLeakCount と同じ）
#define LEAK_COUNT SIGNAL_LOST_MAX_WATER_LEAKS
cbuffer WetFloorBuffer : register(SIGNAL_LOST_CBUFFER_REGISTER(SIGNAL_LOST_WET_FLOOR_BUFFER_SLOT))
{
    float WetTime;
    float RippleStrength;
    float ReflectionStrength;
    // 今描いている面の、水面の細かさ（Ground::DrawWaterSurfaces）。
    // 0 = 床の本体（乾いた床。水たまり・浸水・雨漏りは計算しない）、1〜3 = 水たまりのメッシュ（カメラから遠いほど小さい。WATER_LEVEL_*）
    float WaterSurfaceLevel;
    // 床一面が水に浸かった範囲（xy = x・zの最小、zw = x・zの最大）。範囲がないときは、最小が最大より大きい値にしている。
    float4 FloodRect;
    float4 FloodInletRect;
    // 濡れた足跡（WetFootprints::Fill）。x = 数。1つにつき2つ（xy = 位置、z = sin(向き)、w = cos(向き)/ x = 濡れ具合、y = 左右、z = 裸足か）
    float4 FootprintInfo;
    float4 Footprints[FOOTPRINT_COUNT * SIGNAL_LOST_FOOTPRINT_STRIDE];
    // x = 雨漏りの数、y = 反射の距離による簡略化、z = 主な浸水範囲、w = 右から流入する範囲の水の赤さ（0〜1）。
    // Leaks は xy = 中心のx・z、z = 半径。
    float4 LeakInfo;
    float4 Leaks[LEAK_COUNT];
    // x = 湿った床のつやの強さ（0〜1。Ground::SetFloorSheen。森の地面は0）
    float4 SurfaceInfo;
}

// 定数の印（0 か 1）を見るしきい値（雨漏りの部屋の反射を使うか、SSR を使うか）
#define FLOOR_FLAG_THRESHOLD 0.5f

// 水たまりのメッシュの細かさ（Ground::WaterLevel と同じ値）。メッシュ1つの中では一定なので、分岐は画素ごとにばらつかない
#define WATER_LEVEL_DRY_FLOOR SIGNAL_LOST_WATER_LEVEL_DRY_FLOOR
#define WATER_LEVEL_MIDDLE SIGNAL_LOST_WATER_LEVEL_MIDDLE
#define WATER_LEVEL_NEAR SIGNAL_LOST_WATER_LEVEL_NEAR
// 床の画像を読むときの Mip のずらし（草のような細かい模様を弱める）
#define FLOOR_TEXTURE_MIP_BIAS 1.15f
// 0で割らないための下限、懐中電灯が届いているとみなす下限
#define FLOOR_MIN_DIVISOR 0.001f
#define FLOOR_MIN_BEAM 0.001f

// 頂点シェーダー（litTextureVS）から受け取る値（影と反射の座標も使っている）
struct LIT_PS_IN
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 tex : TEXCOORD0;
    float depth : TEXCOORD1;
    float3 viewPos : TEXCOORD2;
    float3 viewNormal : TEXCOORD3;
    float3 worldPos : TEXCOORD4;
    float3 worldNormal : TEXCOORD5;
    float4 shadowPos : TEXCOORD6;
};

// 2次元の値から0〜1の疑似乱数を作っている（水滴の輪とノイズに使う。水たまりの位置は PuddleCells の表で決めている）
// GroundWaterEffects.cpp の Hash21FrequencyX/Y と HashAmplitude に対応する係数。
static const float2 WATER_HASH21_FREQUENCY = float2(127.1f, 311.7f);
static const float WATER_HASH21_AMPLITUDE = 43758.5453f;

float Hash21(float2 value)
{
    return frac(sin(dot(value, WATER_HASH21_FREQUENCY)) * WATER_HASH21_AMPLITUDE);
}

// 格子の4隅の乱数を、なめらかに補間した値のノイズ
float ValueNoise(float2 value)
{
    const float2 cell = floor(value);
    float2 blend = frac(value);
    blend = blend * blend * (3.0f - 2.0f * blend);

    const float a = Hash21(cell);
    const float b = Hash21(cell + float2(1.0f, 0.0f));
    const float c = Hash21(cell + float2(0.0f, 1.0f));
    const float d = Hash21(cell + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, blend.x), lerp(c, d, blend.x), blend.y);
}

#endif
