// ============================================================================
// シェーダーの部品: ブラウン管風の画面効果（crtOverlayPS.hlsl）が読む画像とサンプラー。
// ・crtOverlayPS.hlsl と、その部品（crtOverlayParts.hlsli）の両方から読み込む。部品のファイルだけを開いたときも
//   Visual Studio の IntelliSense が名前を見つけられるよう、crtOverlayPS.hlsl から順番を変えずに移した。
// ============================================================================

#ifndef SIGNAL_LOST_CRT_OVERLAY_INPUTS_HLSLI
#define SIGNAL_LOST_CRT_OVERLAY_INPUTS_HLSLI
#include "renderingConfig.hlsli"

// 描いた画面（t0）とサンプラー（s0）
Texture2D SceneTexture : register(t0);
// 残像に使う、少し前に写し取って止めておいた画面（PostProcess の m_EchoTexture）
Texture2D EchoTexture : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_CRT_ECHO_TEXTURE_SLOT));
SamplerState LinearSampler : register(s0);
// 深度プリパスの深度（恐怖でピントが奪われる効果）
Texture2D<float> DepthTexture : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_CRT_DEPTH_TEXTURE_SLOT));

#endif
