// ============================================================================
// ファイルの役割: 床と、その上の水たまり・濡れた表現・水しぶきの描画を管理している。
// 主な技術: コードで作る格子状のメッシュ、拡大・回転・移動の行列、法線・UV、濡れた床のシェーダー（wetFloorPS）
// ============================================================================

#pragma once
#include "shader/renderingConfig.hlsli"
#include <wrl/client.h>

#include "VertexBuffer.h"
#include "CorridorFloodWave.h"
#include "IndexBuffer.h"
#include "Shader.h"
#include "Texture.h"
#include"Object.h"
#include"Material.h"
#include "WaterEffectSystem.h"
#include "WaterRippleSimulation.h"
#include "WetFootprints.h"
class Camera;

//-----------------------------------------------------------------------------
// Groundクラス：建物全体の床。濡れた床のシェーダーで水たまりと反射を描き、水滴・波紋はWaterEffectSystemに任せている
//-----------------------------------------------------------------------------
class Ground :public Object 
{
	// 濡れた床のシェーダーへ渡す値（定数バッファb10）
	struct WetFloorBuffer
	{
		// 経過時間（波紋を動かす）、波紋の強さ、反射の強さ、今描いている面の水面の細かさ（WaterLevel）
		float Time;
		float RippleStrength;
		float ReflectionStrength;
		float WaterSurfaceLevel;
		// 床一面が水に浸かった範囲（x・zの最小と最大）。範囲がないときは、最小が最大より大きい値にしている。
		DirectX::SimpleMath::Vector4 FloodRect;
		DirectX::SimpleMath::Vector4 FloodInletRect;
		// 濡れた足跡（WetFootprints::Fill）。x = 数、と、1つにつき2つの値（位置と向き、濡れ具合・左右・裸足か）
		DirectX::SimpleMath::Vector4 FootprintInfo;
		DirectX::SimpleMath::Vector4 Footprints[WetFootprints::MaxCount * WetFootprints::VectorsPerPrint];
		// 天井の雨漏りの真下の水たまり。x = 数、y = 反射の簡略化、z = 主な浸水範囲の赤さ、w = 右の通路の水の赤さ。1つにつき xy = 中心のx・z、z = 半径
		DirectX::SimpleMath::Vector4 LeakInfo;
		DirectX::SimpleMath::Vector4 Leaks[WaterEffectSystem::MaxLeakCount];
		// x = 湿った床のつや（レイトレの粗い反射）の強さ（0〜1）。yzw は使っていない
		DirectX::SimpleMath::Vector4 SurfaceInfo;
	};
	
	// 頂点データ（50x50マスの格子）
	std::vector<VERTEX_3D> m_Vertices;

	// インデックスデータ
	std::vector<unsigned int> m_Indices;

	// 描画するための情報（メッシュに関わる情報）
	IndexBuffer	 m_IndexBuffer; // インデックスバッファ
	VertexBuffer<VERTEX_3D>	m_VertexBuffer; // 頂点バッファ
	// 床のマテリアル（テクスチャはObjectのm_Textureを使っている）
	std::unique_ptr<Material>m_Material;
	int m_SizeX = 0;// 格子の横のマス数
	int m_SizeZ = 0;// 格子の縦のマス数
	// 濡れた床の定数バッファ、経過時間
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_WetFloorBuffer;
	// マス目ごとの水たまりの表（定数バッファb13）。起動時に1回だけ書き込んでいる
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_PuddleCellBuffer;
	float m_WetTime = 0.0f;
	// 電力が戻ったときに反射を強める度合い、電力が戻った瞬間の水面の乱れ、前フレームで電力が戻っていたか
	float m_PowerReflectionBlend = 0.0f;
	float m_PowerSurge = 0.0f;
	bool m_WasPowerRestored = false;
	// 水たまりの位置、天井からの水滴、足元の波紋をまとめて管理している
	WaterEffectSystem m_WaterEffects;
	// 床に残る濡れた足跡
	WetFootprints m_Footprints;
	// 足音や水滴でできた水たまりの波を、GPUの波の式で計算している
	WaterRippleSimulation m_RippleSimulation;
	// 波を進めるのは描画の最初（RunGpuSimulation）なので、更新で受け取った経過時間・中心・浸水した範囲を覚えている
	float m_PendingRippleSeconds = 0.0f;
	DirectX::SimpleMath::Vector2 m_RippleCenter;
	DirectX::SimpleMath::Vector4 m_RippleFloodRect;
	// 波を跳ね返す、床に立った物を上から見た長方形（カメラに近い順）
	std::vector<DirectX::SimpleMath::Vector4> m_RippleObstacles;
	// 雨の強さ（0 = 降っていない。外の森）と、まだ落としていない雨粒の数（1フレームに足せる数を超えた分は次へ持ち越す）
	float m_RainIntensity = 0.0f;
	float m_PendingRainDrops = 0.0f;
	// 湿った床のつやの強さ（0〜1）。建物の床は1、森の土と落ち葉の地面は0（土がぬめって光らないように）
	float m_FloorSheen = 1.0f;
	unsigned int m_RainSeed = 1u;
	// 雨粒を、カメラのまわりの水たまりへ波のおもりとして落としている
	void AddRainRipples(float deltaTime);

	// 本描画と深度プリパスで共通のワールド行列（同じ計算にし、深度を一致させている）
	DirectX::SimpleMath::Matrix MakeWorldMatrix() const;
	// Init の段階：床の格子の頂点とインデックスを作る／シェーダー・定数バッファ・テクスチャ・マテリアルを作る
	void BuildFloorGrid();
	void CreateFloorResources();

	// ---- 水たまりのメッシュ ----
	// 床の本体は乾いた床として描き、水たまり（マス目1つ）・雨漏り1つ・浸水した範囲を、それぞれの形を覆うメッシュで描き重ねている。
	// メッシュごとに、画面の外なら描かず、カメラから遠いほど反射の計算を省いている（LOD）。
	// 水たまりの形そのもの（岸の線）は、今までどおり床のシェーダー（puddleMask.hlsli）で決めている
	enum class WaterLevel
	{
		DryFloor = SIGNAL_LOST_WATER_LEVEL_DRY_FLOOR, // 床の本体
		Far = SIGNAL_LOST_WATER_LEVEL_FAR,      // 遠い：反射の光線を飛ばさない
		Middle = SIGNAL_LOST_WATER_LEVEL_MIDDLE,   // 中くらい：部屋の形との交差だけ
		Near = SIGNAL_LOST_WATER_LEVEL_NEAR,     // 近い：SSRと部屋の形の交差（これまでと同じ）
	};
	// 水たまりのメッシュ1つ（頂点バッファの中の範囲と、画面の外かどうか・遠さを調べる円）
	struct WaterSurface
	{
		DirectX::SimpleMath::Vector2 Center;
		float Radius = 0.0f;
		unsigned int VertexStart = 0;
		unsigned int VertexCount = 0;
	};
	// マス目の水たまりのメッシュ（置き方か床の位置・大きさが変わったときだけ作り直す）
	std::vector<VERTEX_3D> m_PuddleSurfaceVertices;
	VertexBuffer<VERTEX_3D> m_PuddleSurfaceBuffer;
	std::vector<WaterSurface> m_PuddleSurfaces;
	bool m_PuddleSurfacesDirty = true;
	DirectX::SimpleMath::Vector3 m_PuddleSurfacesPosition;
	DirectX::SimpleMath::Vector3 m_PuddleSurfacesScale;
	// 雨漏りと浸水した範囲のメッシュ（広がる・縮むので毎フレーム作り直す）
	std::vector<VERTEX_3D> m_DynamicSurfaceVertices;
	VertexBuffer<VERTEX_3D> m_DynamicSurfaceBuffer;
	std::vector<WaterSurface> m_DynamicSurfaces;
	unsigned int m_DynamicSurfaceCapacity = 0;
	// 細かさごとの、このフレームに描いた水たまりのメッシュの数（デバッグ画面に出す）
	static constexpr int WaterLevelCount = static_cast<int>(WaterLevel::Near) + 1;
	int m_DrawnSurfaceCounts[WaterLevelCount] = {};
	// 水たまりのメッシュを床から浮かせる高さ（約2.5mm）。床と同じ平面だと深度がそろわずちらつくため、わずかに上げている
	// （Ground.cpp と GroundWaterSurfaces.cpp の両方で使う）
	static constexpr float WaterSurfaceLift = 0.05f;
	// 雨漏りの多角形の辺の数（頂点バッファの大きさと、メッシュを作るときの両方で使う）
	static constexpr int LeakOutlineSegments = 24;

	// 床と同じ高さ・同じUVの、水平な多角形を足している（中心から扇形に三角形を並べる）
	void AppendWaterPolygon(std::vector<VERTEX_3D>& vertices,
		const std::vector<DirectX::SimpleMath::Vector2>& outline, float extraHeight = 0.0f) const;
	// xy は対象の柱の x・z、z は水の手前の端、w は有効時の水面の持ち上げ量。
	DirectX::SimpleMath::Vector4 m_DrainTrace = DirectX::SimpleMath::Vector4::Zero;
	// 浸水した水の赤さ（0〜1。1面のループ廊下に押し寄せる水）
	float m_FloodRedness = 0.0f;
	CorridorFloodWave m_FloodWave;
	DirectX::SimpleMath::Vector4 m_FloodInletRect{ 1.0f, 1.0f, 0.0f, 0.0f };
	float m_FloodInletRedness = 0.0f;
	void BuildPuddleSurfaces();
	// 水たまりの置き方か、床の位置・大きさが変わっていたら、マス目の水たまりのメッシュを作り直している
	void RebuildPuddleSurfacesIfChanged();
	void BuildDynamicSurfaces();
	// カメラから見た細かさ（画面の外なら DryFloor を返し、描かない）
	WaterLevel SelectWaterLevel(const WaterSurface& surface, Camera* cam) const;
	// 水たまりのメッシュを描いている（depthOnly なら深度プリパス。それ以外は細かさごとに b10 を書き換えて描く）
	void DrawWaterSurfaces(Camera* cam, bool depthOnly, WetFloorBuffer* wetFloor);
public:
	

	// 格子のメッシュ・シェーダー・テクスチャを作る／電力に合わせて水面を変化させる／床と水の効果を描く／解放する
	void Init();
	void Update();
	void Draw(Camera* cam);
	// 細かさごとの、このフレームに描いた水たまりのメッシュの数（[1] 遠い、[2] 中くらい、[3] 近い）
	int GetDrawnWaterSurfaceCount(int level) const { return level >= 0 && level < WaterLevelCount ? m_DrawnSurfaceCounts[level] : 0; }
	int GetWaterSurfaceTotal() const { return static_cast<int>(m_PuddleSurfaces.size() + m_DynamicSurfaces.size()); }
	// 床は不透明なので、深度プリパスに床の面と水たまりのメッシュを描いている（水滴・波紋の半透明の板は描かない）
	bool WritesDepthPrepass() const override { return true; }
	void DrawDepthPrepass(Camera* cam) override;
	// 描画の最初に、水たまりの波をCompute Shaderで進め、床と壁のシェーダーへ渡している
	void RunGpuSimulation() override;
	void Uninit();
	// 大きさと位置を設定している
	void SetScale(float x, float y, float z) { m_Scale = DirectX::SimpleMath::Vector3(x, y, z); }
	void SetPosition(float x, float y, float z) { m_Position = DirectX::SimpleMath::Vector3(x, y, z); }
	// 床のテクスチャを差し替えている
	void SetTexture(const char* filename);
	// 足元が水面なら波紋を1回作り、作ったらtrueを返している。足音と描画を同じ歩くタイミングにそろえている。
	bool TriggerFootstepRipple(
		const DirectX::SimpleMath::Vector3& position,
		bool sprinting);
	// 足元が水面なら、音もレンズの曇りも出さずに、水たまりの波だけを立てている（自動撮影で、歩いた跡の波を写すため）
	void AddRippleImpulse(const DirectX::SimpleMath::Vector3& position, float radius, float strength)
	{
		if (m_WaterEffects.IsInsidePuddle(position))
		{
			m_RippleSimulation.AddImpulse(
				DirectX::SimpleMath::Vector2(position.x, position.z), radius, strength);
		}
	}
	// 雨の強さ（0〜1）。0より大きいと、カメラのまわりの水たまりに雨粒の輪が広がる（外の森。ForestRain と同じ雨）
	void SetRainIntensity(float intensity) { m_RainIntensity = intensity; }
	// 湿った床のつや（水たまりの外の床にも映る、レイトレの粗い反射）の強さ（0〜1）。森の地面は0にしている
	void SetFloorSheen(float strength) { m_FloorSheen = strength; }
	// 波を計算する範囲を作り直している（resolution = マス目の数、worldSize = 範囲の一辺）。
	// 外の森は広く、普段の範囲（一辺192 ≒ 8メートル）では少し離れた水たまりに雨の輪が出ないため、広げている
	void SetRippleArea(int resolution, float worldSize)
	{
		m_RippleSimulation.Uninit();
		m_RippleSimulation.Init(resolution, worldSize);
	}
	// その位置が水たまり（または水に浸かった範囲）の中かを返している
	bool IsInsidePuddle(
		const DirectX::SimpleMath::Vector3& position) const;
	// 見えている水面（水たまりのメッシュと同じ楕円）から margin 以内かを返している（外の森の草を、水面に生やさないため）
	bool IsNearVisiblePuddle(
		const DirectX::SimpleMath::Vector3& position, float margin) const;
	// x・z の範囲を、床一面が水に浸かった場所にしている（1面の西棟）。描画・足音・波紋のすべてに反映される。
	void SetFloodRegion(
		const DirectX::SimpleMath::Vector2& minimum,
		const DirectX::SimpleMath::Vector2& maximum)
	{
		m_WaterEffects.SetFloodRegion(minimum, maximum);
	}
	// 浸水した水の赤さ（0〜1）を決めている（1面のループ廊下に押し寄せる水。西棟の水は0のまま）
	void DrawCorridorFloodWave();
	void SetFloodRedness(float redness) { m_FloodRedness = redness; }
	void SetCorridorFloodFront(float distance, float strength)
	{
		m_FloodWave.SetFront(distance, strength);
	}
	void SetCorridorFloodInlet(const DirectX::SimpleMath::Vector4& rect, float redness)
	{
		m_FloodInletRect = rect;
		m_FloodInletRedness = redness;
	}
	// 西棟の浸水面の高さと、排水後に湿りが残る柱の位置を設定する。
	void SetDrainTrace(const DirectX::SimpleMath::Vector2& column, float edgeZ, float progress);
	// 一歩ごとに、濡れた足跡を残すかを決めている（水の中の一歩なら、その後の数歩に濡れた靴の跡を残す）。
	// プレイヤーの足音（TriggerFootstepRipple）と、自動撮影の歩いた扱いから呼んでいる
	void RecordFootstep(const DirectX::SimpleMath::Vector3& position)
	{
		m_Footprints.OnPlayerStep(position, IsInsidePuddle(position));
	}
	// 足跡を1つ足している（2面の「誰か」の裸足の足跡）。yawは足の向き、sideは右足1・左足-1
	void AddFootprint(const DirectX::SimpleMath::Vector2& position, float yaw, float side, bool bare, float wetness)
	{
		m_Footprints.Add(position, yaw, side, bare, wetness);
	}
	// 天井の雨漏りを足している（centerの真上から水滴が落ち続け、真下の水たまりが growSeconds かけて半径 maxRadius まで広がる）
	void AddLeak(const DirectX::SimpleMath::Vector2& center, float maxRadius, float growSeconds);
	// プレイヤーが水から出た瞬間なら、その場所を返してtrueにしている（1回だけ）
	bool ConsumeWaterExit(DirectX::SimpleMath::Vector2& exitPoint) { return m_Footprints.ConsumeWaterExit(exitPoint); }
	// 水たまりを決まった場所に置き直している（2面の廊下）。足音・波紋・水滴・シェーダーの表のすべてに反映される。
	void SetPuddleLayout(const WaterEffectSystem::PuddleLayout& layout);
	// 頂点をワールド座標に変換したものを返している
	std::vector<VERTEX_3D>GetVertices();
};
