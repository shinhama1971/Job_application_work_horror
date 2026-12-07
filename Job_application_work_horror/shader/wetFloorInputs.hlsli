// ============================================================================
// シェーダーの部品: 濡れた床（wetFloorPS.hlsl）の入力。床のテクスチャとサンプラー、濡れた床の定数バッファ（b10）、
// 定数の印を見るしきい値。
// ・床のシェーダーと、その部品（puddleReflection.hlsli など）の両方から読み込む。部品のファイルだけを開いたときも
//   Visual Studio の IntelliSense が名前を見つけられるよう、wetFloorPS.hlsl の先頭から移した。
// ============================================================================

#ifndef SIGNAL_LOST_WET_FLOOR_INPUTS_HLSLI
#define SIGNAL_LOST_WET_FLOOR_INPUTS_HLSLI
#include "renderingConfig.hlsli"

// 床のテクスチャ（t0）とサンプラー（s0）
Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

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

#endif
