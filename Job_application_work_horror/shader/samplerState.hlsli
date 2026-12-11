// ============================================================================
// シェーダーの部品: 面の画像を読む共通のサンプラー g_SamplerState（s0）。
// ・面を描くシェーダー（litTexturePS・wetFloorPS・mirrorPS・viewModel*PS）と、それを使う部品（rayReflection.hlsli・
//   pbrLighting.hlsli・pointShadow.hlsli）の両方から読み込む。部品のファイルだけを開いたときも、Visual Studio の
//   IntelliSense が名前を見つけられるよう、それぞれのシェーダーの宣言をここにまとめた。
// ============================================================================

#ifndef SIGNAL_LOST_SAMPLER_STATE_HLSLI
#define SIGNAL_LOST_SAMPLER_STATE_HLSLI

SamplerState g_SamplerState : register(s0);

#endif
