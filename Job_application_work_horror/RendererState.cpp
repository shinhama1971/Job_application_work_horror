// ============================================================================
// ファイルの役割: ライト・マテリアル・深度・行列など、描画の状態をシェーダーへ設定している。
// 主な技術: 定数バッファの更新、深度ステンシルの状態の切り替え、行列の転置
// ============================================================================

#include "Renderer.h"
#include "Application.h"

#include <algorithm>

using namespace DirectX::SimpleMath;

namespace
{
	// シェーダーの番号（common.hlsl・roomOcclusion.hlsli・waterCaustics.hlsli の register と合わせる）：
	// デバッグ表示の b7、部屋の形の b11、水面の光と反射の b12、水たまりの波の高さの t9
	constexpr UINT DebugViewBufferSlot = SIGNAL_LOST_DEBUG_VIEW_BUFFER_SLOT;
	constexpr UINT RoomOcclusionBufferSlot = SIGNAL_LOST_ROOM_OCCLUSION_BUFFER_SLOT;
	constexpr UINT WaterCausticsBufferSlot = SIGNAL_LOST_WATER_CAUSTICS_BUFFER_SLOT;
	constexpr UINT RippleHeightTextureSlot = SIGNAL_LOST_RIPPLE_HEIGHT_TEXTURE_SLOT;
}

//--------------------------------------------------------------------------------------
// 懐中電灯と環境光を定数バッファ（b3）へ送っている。懐中電灯の点灯は FlashlightEnabled で切り替える
void Renderer::SetLight(LIGHT Light)
{
	m_Light = Light;
	m_Light.Enable = TRUE;
	m_pDeviceContext->UpdateSubresource(
		m_pLightBuffer.Get(), 0, NULL, &m_Light, 0, 0);

}

// デバッグ表示の番号と、2面の壁の湿り気の強さを設定している
void Renderer::SetDebugViewMode(int mode, float wallDampStrength)
{
	m_DebugView.Mode = mode;
	m_DebugView.WallDampStrength = wallDampStrength;
	UploadDebugViewBuffer();
}

// 壁の古さと、ホラーの跡の濃さを0〜1に収めて設定している
void Renderer::SetWallWeathering(float weathering, float horrorMarks)
{
	m_DebugView.WallWeathering = weathering < 0.0f ? 0.0f : (weathering > 1.0f ? 1.0f : weathering);
	m_DebugView.HorrorMarksStrength = horrorMarks < 0.0f ? 0.0f : (horrorMarks > 1.0f ? 1.0f : horrorMarks);
	UploadDebugViewBuffer();
}

// 周回の深さを0〜1に収めて設定している（変わらなければ送り直さない）
void Renderer::SetLoopDepth(float depth)
{
	const float clamped = depth < 0.0f ? 0.0f : (depth > 1.0f ? 1.0f : depth);
	if (clamped == m_DebugView.LoopDepth)
	{
		return;
	}
	m_DebugView.LoopDepth = clamped;
	UploadDebugViewBuffer();
}

// 1面の部屋の腐り具合を0〜1に収めて設定している（変わらなければ送り直さない）
void Renderer::SetRoomDecay(float decay)
{
	const float clamped = decay < 0.0f ? 0.0f : (decay > 1.0f ? 1.0f : decay);
	if (clamped == m_DebugView.RoomDecay)
	{
		return;
	}
	m_DebugView.RoomDecay = clamped;
	UploadDebugViewBuffer();
}

// 霧の倍率（距離の霧・床の近くの霧・流れるもや・光の筋）を設定している。負の値は0にし、変わらなければ送り直さない
void Renderer::SetFogTuning(float distanceFog, float heightFog, float mist, float lightShafts)
{
	const auto nonNegative = [](float value) { return value < 0.0f ? 0.0f : value; };
	const float distanceScale = nonNegative(distanceFog);
	const float heightScale = nonNegative(heightFog);
	const float mistScale = nonNegative(mist);
	const float shaftScale = nonNegative(lightShafts);
	if (distanceScale == m_DebugView.DistanceFogScale && heightScale == m_DebugView.HeightFogScale &&
		mistScale == m_DebugView.MistScale && shaftScale == m_DebugView.LightShaftScale)
	{
		return;
	}
	m_DebugView.DistanceFogScale = distanceScale;
	m_DebugView.HeightFogScale = heightScale;
	m_DebugView.MistScale = mistScale;
	m_DebugView.LightShaftScale = shaftScale;
	UploadDebugViewBuffer();
}

// コンクリート・鉄・木・塗装に貼る細かい凹凸の強さを設定している。負の値は0にし、変わらなければ送り直さない
void Renderer::SetSurfaceDetailTuning(float concrete, float metal, float wood, float paint)
{
	const auto nonNegative = [](float value) { return value < 0.0f ? 0.0f : value; };
	const float concreteStrength = nonNegative(concrete);
	const float metalStrength = nonNegative(metal);
	const float woodStrength = nonNegative(wood);
	const float paintStrength = nonNegative(paint);
	if (concreteStrength == m_DebugView.ConcreteDetailStrength && metalStrength == m_DebugView.MetalDetailStrength &&
		woodStrength == m_DebugView.WoodDetailStrength && paintStrength == m_DebugView.PaintDetailStrength)
	{
		return;
	}
	m_DebugView.ConcreteDetailStrength = concreteStrength;
	m_DebugView.MetalDetailStrength = metalStrength;
	m_DebugView.WoodDetailStrength = woodStrength;
	m_DebugView.PaintDetailStrength = paintStrength;
	UploadDebugViewBuffer();
}

// 外の森の雨で岩・樹皮・研究所の外壁が濡れる強さと、水の筋の時間を設定している。
// 値は b7（デバッグ表示と壁の古さの定数バッファ）の、使っていなかった詰め物の場所に入れている。
// 雨の間は時間が毎フレーム変わるので、毎フレーム送っている（同じ値なら送らない）
void Renderer::SetRainWetness(float wetness, float time)
{
	const float clamped = wetness < 0.0f ? 0.0f : (wetness > 1.0f ? 1.0f : wetness);
	if (clamped == m_DebugView.RainWetness && time == m_DebugView.RainTime)
	{
		return;
	}
	m_DebugView.RainWetness = clamped;
	m_DebugView.RainTime = time;
	UploadDebugViewBuffer();
}

// 部屋の角の暗がりに使う壁の形（最大32個）と、床・天井の高さ・強さを定数バッファ（b11）へ送っている
void Renderer::SetRoomOcclusion(
	const Vector4* boxes, unsigned int boxCount,
	float floorY, float ceilingY, float strength)
{
	if (!m_pRoomOcclusionBuffer)
	{
		return;
	}
	ROOM_OCCLUSION_BUFFER buffer{};
	buffer.BoxCount = boxes == nullptr ? 0u
		: (boxCount < ROOM_OCCLUSION_BUFFER::MaxBoxes ? boxCount : ROOM_OCCLUSION_BUFFER::MaxBoxes);
	for (unsigned int i = 0; i < buffer.BoxCount; ++i)
	{
		buffer.Boxes[i] = boxes[i];
	}
	buffer.FloorY = floorY;
	buffer.CeilingY = ceilingY;
	buffer.Strength = strength;
	// 音の輪は、部屋の形を置き直しても今の値のまま残している
	for (unsigned int i = 0; i < ROOM_OCCLUSION_BUFFER::MaxEchoPulses; ++i)
	{
		buffer.EchoPulses[i] = m_RoomOcclusion.EchoPulses[i];
		buffer.EchoPulseStrength[i] = m_RoomOcclusion.EchoPulseStrength[i];
	}
	m_RoomOcclusion = buffer;
	++m_RoomOcclusionVersion;
	m_pDeviceContext->UpdateSubresource(
		m_pRoomOcclusionBuffer.Get(), 0, NULL, &buffer, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		RoomOcclusionBufferSlot, 1, m_pRoomOcclusionBuffer.GetAddressOf());
}

void Renderer::SetEchoPulses(const Vector4* pulses, const float* strengths, unsigned int count)
{
	if (!m_pRoomOcclusionBuffer)
	{
		return;
	}
	for (unsigned int i = 0; i < ROOM_OCCLUSION_BUFFER::MaxEchoPulses; ++i)
	{
		const bool used = pulses != nullptr && strengths != nullptr && i < count;
		m_RoomOcclusion.EchoPulses[i] = used ? pulses[i] : Vector4::Zero;
		m_RoomOcclusion.EchoPulseStrength[i] = Vector4(used ? strengths[i] : 0.0f, 0.0f, 0.0f, 0.0f);
	}
	m_pDeviceContext->UpdateSubresource(
		m_pRoomOcclusionBuffer.Get(), 0, NULL, &m_RoomOcclusion, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		RoomOcclusionBufferSlot, 1, m_pRoomOcclusionBuffer.GetAddressOf());
}

// 水面の光の揺らぎの値を、ピクセルシェーダーのb12へ設定している
void Renderer::SetWaterCaustics(
	const Vector4& floodRect, float waterY, float time, float strength, const Vector4& drainTrace)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.FloodRect = floodRect;
	m_WaterCaustics.WaterY = waterY;
	m_WaterCaustics.Time = time;
	m_WaterCaustics.Strength = strength;
	m_WaterCaustics.DrainTrace = drainTrace;
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 1面の濁流が壁に残した濡れた跡を覚えている（b12 へは、毎フレーム呼ばれる SetWaterCausticsView がまとめて送る）
void Renderer::SetFloodWallStain(const Vector4& stain)
{
	m_WaterCaustics.FloodWallStain = stain;
}

// 水面の光の揺らぎで使うビュー行列を覚え、b12へ設定し直している。ビュー行列のb1は頂点シェーダーにしか設定していないため、
// ピクセルシェーダーで使う分はこの定数バッファで渡している。
void Renderer::SetWaterCausticsView(const Matrix& view)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.View = view.Transpose();
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 水たまりの波の高さのテクスチャをピクセルシェーダーのt9へ、範囲と強さをb12へ設定している
void Renderer::SetWaterRipples(ID3D11ShaderResourceView* heightTexture,
	const Vector2& origin, float worldSize, float strength)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.Ripple = Vector4(origin.x, origin.y, worldSize, heightTexture != nullptr ? strength : 0.0f);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
	m_pDeviceContext->PSSetShaderResources(RippleHeightTextureSlot, 1, &heightTexture);
}

// 水面の反射の方式と、SSRで使う射影行列をb12へ設定している
void Renderer::SetReflectionMode(int mode, const Matrix& projection)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.Projection = projection.Transpose();
	// z（小物の箱の数）は SetReflectionProps が決めるため、そのまま残している
	m_WaterCaustics.Reflection.x = static_cast<float>(mode);
	m_WaterCaustics.Reflection.y = 0.0f;
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

void Renderer::SetReflectionHistory(const Matrix& viewProjection, const Vector4& depth)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.PreviousReflectionViewProjection = viewProjection.Transpose();
	m_WaterCaustics.PreviousReflectionDepth = depth;
	m_WaterCaustics.Reflection.y = 1.0f;
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, nullptr, &m_WaterCaustics, 0, 0);
}

// 水たまりのレイ反射で、画面の外の物を環境マップ（t14）から読めるかと、環境マップを撮った位置をb12へ設定している（変わらなければ送り直さない）
void Renderer::SetReflectionEnvironment(bool available, const Vector3& captureCenter)
{
	const float value = available ? 1.0f : 0.0f;
	const Vector4 center(captureCenter.x, captureCenter.y, captureCenter.z, 0.0f);
	if (!m_pWaterCausticsBuffer ||
		(m_WaterCaustics.Reflection.w == value && m_WaterCaustics.ReflectionProbeCenter == center))
	{
		return;
	}
	m_WaterCaustics.Reflection.w = value;
	m_WaterCaustics.ReflectionProbeCenter = center;
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 2面の「血の手形」の異変の手形をb12へ設定している（渡さなかった分は見え方0にして描かない）
void Renderer::SetWallHandprints(const Vector4* handprints, int count)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	for (int index = 0; index < WATER_CAUSTICS_BUFFER::MaxHandprints; ++index)
	{
		m_WaterCaustics.Handprints[index] = (handprints != nullptr && index < count) ? handprints[index] : Vector4::Zero;
	}
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 2面の「水たまり」の異変の人影をb12へ設定している（レイ反射で、反射の光線と人影の形を交差させる）
void Renderer::SetPuddleFigure(const Vector3& footPosition, float visibility, bool hanging)
{
	// 天井に逆さまに張り付いた人影は、見え方を負にして床のシェーダーへ知らせている
	if (hanging)
	{
		visibility = -visibility;
	}
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.PuddleFigure = m_FigureOverride
		? Vector4(m_PuddleFigureOverride.x, m_PuddleFigureOverride.y, m_PuddleFigureOverride.z, 1.0f)
		: Vector4(footPosition.x, footPosition.y, footPosition.z, visibility);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 2面の「見えない影」の異変の人影をb12へ設定している（壁と床のシェーダーで、光がその形に遮られるかを調べる）
void Renderer::SetUnseenFigure(const Vector3& footPosition, float visibility)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.UnseenFigure = m_FigureOverride
		? Vector4(m_UnseenFigureOverride.x, m_UnseenFigureOverride.y, m_UnseenFigureOverride.z, 1.0f)
		: Vector4(footPosition.x, footPosition.y, footPosition.z, visibility);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 2面の壁の鏡に映す自分の体をb12へ設定している（鏡のシェーダーが、光線と体の距離場を交差させる）
void Renderer::SetMirrorSelf(const Vector3& footPosition, const Vector3& right, const Vector3& forward, float swing, bool visible)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.MirrorSelf = Vector4(footPosition.x, footPosition.y, footPosition.z, visible ? 1.0f : 0.0f);
	m_WaterCaustics.MirrorSelfBasis = Vector4(right.x, right.z, forward.x, forward.z);
	m_WaterCaustics.MirrorSelfMotion = Vector4(swing, 0.0f, 0.0f, 0.0f);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 鏡の異変の、鏡にだけ映る人影をb12へ設定している（鏡のシェーダーが、反射の光線と人影の形を交差させる）
void Renderer::SetMirrorFigure(const Vector3& footPosition, float visibility)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.MirrorFigure = Vector4(footPosition.x, footPosition.y, footPosition.z, visibility);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// プレイヤーの体の位置・向き・手足の振りをb12へ設定している（figureShadow.hlsli の GetPlayerBodyShadow が使う）
void Renderer::SetPlayerBody(const Vector3& footPosition, const Vector3& forward, float swing, bool castsShadow)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	m_WaterCaustics.PlayerBody = Vector4(footPosition.x, footPosition.y, footPosition.z, castsShadow ? 1.0f : 0.0f);
	m_WaterCaustics.PlayerBodyPose = Vector4(forward.x, forward.z, swing, 0.0f);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// 計測モード用に、2つの人影を指定した位置へ置き続けている（解除したときは、次に場面が設定するまで消している）
void Renderer::SetFigureOverride(bool enabled, const Vector3& puddleFoot, const Vector3& unseenFoot)
{
	m_FigureOverride = enabled;
	m_PuddleFigureOverride = puddleFoot;
	m_UnseenFigureOverride = unseenFoot;
	SetPuddleFigure(Vector3::Zero, 0.0f);
	SetUnseenFigure(Vector3::Zero, 0.0f);
}

// レイ反射で水面に映す小物の箱をb12へ設定している（数は Reflection.z に入れている）
void Renderer::SetReflectionProps(const Vector4* props, int count)
{
	if (!m_pWaterCausticsBuffer)
	{
		return;
	}
	const int clamped = props == nullptr ? 0 : (std::clamp)(count, 0, WATER_CAUSTICS_BUFFER::MaxReflectionProps);
	for (int index = 0; index < clamped * WATER_CAUSTICS_BUFFER::ReflectionPropVectorCount; ++index)
	{
		m_WaterCaustics.ReflectionProps[index] = props[index];
	}
	m_WaterCaustics.Reflection.z = static_cast<float>(clamped);
	m_pDeviceContext->UpdateSubresource(
		m_pWaterCausticsBuffer.Get(), 0, NULL, &m_WaterCaustics, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		WaterCausticsBufferSlot, 1, m_pWaterCausticsBuffer.GetAddressOf());
}

// デバッグ表示と壁の古さの定数バッファ（b7）を、覚えている中身で更新している
void Renderer::UploadDebugViewBuffer()
{
	if (!m_pDebugViewBuffer)
	{
		return;
	}
	m_pDeviceContext->UpdateSubresource(
		m_pDebugViewBuffer.Get(), 0, NULL, &m_DebugView, 0, 0);
	m_pDeviceContext->PSSetConstantBuffers(
		DebugViewBufferSlot, 1, m_pDebugViewBuffer.GetAddressOf());
}

//--------------------------------------------------------------------------------------
// マテリアルを定数バッファ（b4）へ送っている
//--------------------------------------------------------------------------------------
void Renderer::SetMaterial(MATERIAL Material)
{
	m_pDeviceContext->UpdateSubresource(
		m_pMaterialBuffer.Get(), 0, NULL, &Material, 0, 0);
}

//--------------------------------------------------------------------------------------
// UVの行列を設定している（テクスチャのどの範囲を使うか）
//--------------------------------------------------------------------------------------
void Renderer::SetUV(float u, float v, float uw, float vh)
{
	// UVを(uw, vh)倍に拡大し、(u, v)だけずらす行列を作っている
	Matrix mat = Matrix::CreateScale(uw, vh, 1.0f);
	mat *= Matrix::CreateTranslation(u, v, 0.0f).Transpose();
	m_pDeviceContext->UpdateSubresource(
		m_pTextureBuffer.Get(), 0, NULL, &mat, 0, 0);
}

//--------------------------------------------------------------------------------------
// 深度バッファへの書き込みをするかを設定している。
// falseでも深度テスト（手前の物に隠れる判定）は続け、書き込みだけを止めている。
// 半透明・加算合成の物が、後から描く奥の物を隠してしまわないようにするために使っている。
//--------------------------------------------------------------------------------------
void Renderer::SetDepthEnable(bool Enable)
{
	if (Enable) 
	{
		// 深度テストと書き込みの両方を行っている
		m_pDeviceContext->OMSetDepthStencilState(
			m_pDepthStateEnable.Get(), NULL);
	}
	else
	{
		// 深度テストは行い、書き込みだけを止めている
		m_pDeviceContext->OMSetDepthStencilState(
			m_pDepthStateDisable.Get(), NULL);
	}
}

//--------------------------------------------------------------------------------------
// 2D描画用の行列を、描画解像度の大きさの座標系（左上が原点、1単位＝1画素）で設定している
//--------------------------------------------------------------------------------------
void Renderer::SetWorldViewProjection2D()
{
	SetWorldViewProjection2D(
		static_cast<float>(Application::GetWidth()),
		static_cast<float>(Application::GetHeight()));
}

//--------------------------------------------------------------------------------------
// 2D描画用の行列を、指定した大きさの座標系（左上が原点）で設定している
//--------------------------------------------------------------------------------------
void Renderer::SetWorldViewProjection2D(float width, float height)
{
	Matrix world = Matrix::Identity;			// ワールド行列は単位行列にしている
	world = world.Transpose();			// シェーダーに合わせて転置している
	m_pDeviceContext->UpdateSubresource(
		m_pWorldBuffer.Get(), 0, NULL, &world, 0, 0);

	Matrix view = Matrix::Identity;			// ビュー行列も単位行列にしている
	view = view.Transpose();			// 転置している
	m_pDeviceContext->UpdateSubresource(
		m_pViewBuffer.Get(), 0, NULL, &view, 0, 0);

	// 正射影で、左上を(0, 0)、右下を(width, height)にしている
	Matrix projection = DirectX::XMMatrixOrthographicOffCenterLH(
		0.0f,
		width,											// 右端のX
		height,											// 下端のY
		0.0f,											// 上端のY
		0.0f,
		1.0f);

	projection = projection.Transpose();

	m_pDeviceContext->UpdateSubresource(
		m_pProjectionBuffer.Get(), 0, NULL, &projection, 0, 0);
}

//--------------------------------------------------------------------------------------
// ワールド行列を設定している
//--------------------------------------------------------------------------------------
void Renderer::SetWorldMatrix(Matrix* WorldMatrix)
{
	Matrix world;
	world = WorldMatrix->Transpose(); // シェーダーの mul(v, M) に合わせて転置している

	// ワールド行列をGPUへ送っている
	m_pDeviceContext->UpdateSubresource(
		m_pWorldBuffer.Get(), 0, NULL, &world, 0, 0);
}

//--------------------------------------------------------------------------------------
// ビュー行列を設定している
//--------------------------------------------------------------------------------------
void Renderer::SetViewMatrix(Matrix* ViewMatrix)
{
	Matrix view;
	view = ViewMatrix->Transpose(); // 転置している

	// ビュー行列をGPUへ送っている
	m_pDeviceContext->UpdateSubresource(
		m_pViewBuffer.Get(), 0, NULL, &view, 0, 0);
}

//--------------------------------------------------------------------------------------
// 射影行列を設定している
//--------------------------------------------------------------------------------------
void Renderer::SetProjectionMatrix(Matrix* ProjectionMatrix)
{
	Matrix projection;
	projection = ProjectionMatrix->Transpose(); // 転置している

	// 射影行列をGPUへ送っている
	m_pDeviceContext->UpdateSubresource(
		m_pProjectionBuffer.Get(), 0, NULL, &projection, 0, 0);
}

