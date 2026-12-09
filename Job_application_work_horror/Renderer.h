// ============================================================================
// ファイルの役割: Direct3D 11のデバイス、描画の状態、ライト、各種の定数バッファを管理している。
// 主な技術: Direct3D 11、スワップチェーン、深度・ブレンド・ラスタライザーの状態、デバッグレイヤー
// このヘッダーでは、頂点・ライト・マテリアルなどシェーダーと共有する型と、描画の共通の操作を宣言している。
// ============================================================================

#pragma once
#include "shader/renderingConfig.hlsli"
#include <limits>
#include	<d3d11.h>
#include	<DirectXMath.h>
#include	<SimpleMath.h>
#include	<io.h>
#include	<string>
#include	<vector>
#include	<d3dcompiler.h>
#include	<filesystem>
#include	<cstddef>
#include	<locale.h>
#include	<wrl/client.h>

// 外部ライブラリをリンクしている
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")


// 3Dの頂点データ（位置・法線・色・テクスチャ座標）。全シェーダーで同じ並びを使っている
struct VERTEX_3D
{
	DirectX::SimpleMath::Vector3 position;
	DirectX::SimpleMath::Vector3 normal;
	DirectX::SimpleMath::Color color;
	DirectX::SimpleMath::Vector2 uv;
};

// ブレンドステート（色の重ね方）
enum EBlendState {
	BS_NONE = 0,							// 半透明の合成なし
	BS_ALPHABLEND,							// 半透明の合成（アルファブレンド）
	BS_ADDITIVE,							// 加算合成
	BS_SUBTRACTION,							// 減算合成
	MAX_BLENDSTATE
};

// 懐中電灯（カメラの位置から出るスポットライト）と環境光。定数バッファb3でシェーダーへ渡している。
struct LIGHT
{
	// ライトの計算をするか
	BOOL Enable;
	BOOL FlashlightEnabled;		// FALSEなら懐中電灯の光を計算せず、環境光だけにしている
	float Intensity;			// 懐中電灯の明るさ（電池の残りやちらつきで毎フレーム変わる）
	float Range;				// 懐中電灯の光が届く距離
	DirectX::SimpleMath::Vector4 Direction;	// ビュー空間での光の向き（手ぶれで少し揺れる）
	DirectX::SimpleMath::Color Diffuse;		// 懐中電灯の光の色
	DirectX::SimpleMath::Color Ambient;		// 環境光（光が当たらない場所の最低限の明るさ）
	DirectX::SimpleMath::Vector4 SpotParams; // x=内側の円錐のcos、y=外側の円錐のcos、z=縁のぼかし指数、w=電池の弱り（0〜1）
};

// HLSLの定数バッファと同じ大きさになっているかを、コンパイル時に確かめている
static_assert(sizeof(LIGHT) == 80, "LIGHT must match the HLSL constant-buffer layout");

// 点光源1個分。StructuredBufferでシェーダーへ渡すため、common.hlslのENVIRONMENT_POINT_LIGHTと同じ並びにしている。
// PositionRange.w は影響の半径で、この距離で明るさが0になるようにシェーダー側で弱めている。
struct ENVIRONMENT_POINT_LIGHT
{
	// xyz=位置、w=影響の半径
	DirectX::SimpleMath::Vector4 PositionRange;
	// xyz=色、w=強さ
	DirectX::SimpleMath::Vector4 ColorIntensity;
};

static_assert(sizeof(ENVIRONMENT_POINT_LIGHT) == 32,
	"Environment point light must match HLSL layout");

// デバッグ表示と壁の古さの定数バッファ（b7）
struct DEBUG_VIEW_BUFFER
{
    // デバッグ表示の番号（0は普段の画面）、2面の壁の湿り気の強さ
    int Mode;
    float WallDampStrength;
    // 壁の古さ（0〜1）。パネルの継ぎ目・穴・ひび・水の垂れた跡・床際の水位線・カビの濃さ。
    // 面ごとに雰囲気を変えるため、各SceneのInitで設定している。
    float WallWeathering;
    // 壁の古さに混ぜるホラーの跡（血の手形・引っかき傷・血の垂れ跡）の濃さ（0〜1）。
    // 2面は異変として手形や傷を出すため、決まった跡は描かない（0）。
    float HorrorMarksStrength;
    // 2面の周回の深さ（0〜1）。周回が進むほど、廊下の色調が赤黒く沈み、霧が濃くなる（shader/horrorGrade.hlsli）
    float LoopDepth;
    // 外の森の雨で、岩・樹皮・研究所の外壁が濡れる強さ（0〜1）と、水の筋を流す時間（秒）（shader/forestWetness.hlsli。ForestRain が設定する）
    float RainWetness;
    float RainTime;
    // 1面の部屋の腐り具合（0〜1）。周回ごとに進み、壁のカビ・垂れ跡・血の跡・水の跡が広がる（shader/wallSurface.hlsli）
    float RoomDecay;
	// 霧の倍率（1 で本編と同じ、0 で消す）：距離の霧・床の近くの霧・流れるもや・照明から落ちる光の筋。
	// デバッグ画面の「技術の比較」で、霧を消して反射の映り込みを見比べたり、濃さを調整したりする（Renderer::SetFogTuning）
	float DistanceFogScale;
	float HeightFogScale;
	float MistScale;
	float LightShaftScale;
	// コンクリート・鉄・木・塗装に貼る、画像の細かい凹凸の強さ（1 で本編と同じ、0 で貼らない。shader/surfaceTextures.hlsli）。
	// デバッグ画面の「技術の比較」で、貼る前と見比べたり強さを調整したりする（Renderer::SetSurfaceDetailTuning）
	float ConcreteDetailStrength;
	float MetalDetailStrength;
	float WoodDetailStrength;
	float PaintDetailStrength;
};

static_assert(sizeof(DEBUG_VIEW_BUFFER) == 64, "Debug view buffer must be 64 bytes");

// デバッグ表示の番号（DEBUG_VIEW_BUFFER::Mode。shader/common.hlsl の DEBUG_VIEW_* と DebugUI の並びと同じ）
namespace ShaderDebugView
{
    constexpr int Final = SIGNAL_LOST_DEBUG_VIEW_FINAL;
    constexpr int Normal = SIGNAL_LOST_DEBUG_VIEW_NORMAL;
    constexpr int FlashlightShadow = SIGNAL_LOST_DEBUG_VIEW_FLASHLIGHT_SHADOW;
    constexpr int Lighting = SIGNAL_LOST_DEBUG_VIEW_LIGHTING;
    constexpr int Puddle = SIGNAL_LOST_DEBUG_VIEW_PUDDLE;
    constexpr int Reflection = SIGNAL_LOST_DEBUG_VIEW_REFLECTION;
    constexpr int WallDamp = SIGNAL_LOST_DEBUG_VIEW_WALL_DAMP;
    constexpr int LightTiles = SIGNAL_LOST_DEBUG_VIEW_LIGHT_TILES;
    constexpr int Fullbright = SIGNAL_LOST_DEBUG_VIEW_FULLBRIGHT;
    constexpr int PbrMaterial = SIGNAL_LOST_DEBUG_VIEW_PBR_MATERIAL;
    constexpr int AmbientOcclusion = SIGNAL_LOST_DEBUG_VIEW_AMBIENT_OCCLUSION;
    constexpr int FullbrightReflection = SIGNAL_LOST_DEBUG_VIEW_FULLBRIGHT_REFLECTION;
    constexpr int GrassLod = SIGNAL_LOST_DEBUG_VIEW_GRASS_LOD;
    constexpr int Count = GrassLod + 1;
}

// 部屋の角の暗がり（shader/roomOcclusion.hlsli の RoomOcclusionBuffer、b11）と同じ並びにしている。
struct ROOM_OCCLUSION_BUFFER
{
    // 壁の数の上限
    static constexpr unsigned int MaxBoxes = SIGNAL_LOST_MAX_ROOM_OCCLUSION_BOXES;
    // タイル照明では壁の有無を1つのuintに詰める。
    static_assert(MaxBoxes <= std::numeric_limits<unsigned int>::digits);
    // 壁を上から見た長方形。x,y = 中心のx・z、z,w = 幅と奥行きの半分。
    DirectX::SimpleMath::Vector4 Boxes[MaxBoxes];
    unsigned int BoxCount;  // 0なら暗がりを付けない
    // 床と天井の高さ、暗がりの強さ
    float FloorY;
    float CeilingY;
    float Strength;
    // 音で輪郭が浮かぶ部屋の音の輪（xyz = 音が出た所、w = 今の半径）と強さ（x）。SetEchoPulses で毎フレーム書き換える
    static constexpr unsigned int MaxEchoPulses = SIGNAL_LOST_MAX_ECHO_PULSES;
    DirectX::SimpleMath::Vector4 EchoPulses[MaxEchoPulses];
    DirectX::SimpleMath::Vector4 EchoPulseStrength[MaxEchoPulses];
};

static_assert(sizeof(ROOM_OCCLUSION_BUFFER) == 16 * (33 + 2 * SIGNAL_LOST_MAX_ECHO_PULSES), "Room occlusion buffer must match HLSL layout");

// 水面の光の揺らぎ（コースティクス）の定数バッファ（shader/waterCaustics.hlsliのWaterCausticsBuffer、b12と同じ並び）
struct WATER_CAUSTICS_BUFFER
{
    // プレイヤーの視点のビュー行列（転置済み）。懐中電灯はこの視点から照らしているため、反射を描くときもこの行列を使う
    DirectX::SimpleMath::Matrix View;
    // 床一面が水に浸かった範囲。x,y = x・zの最小、z,w = x・zの最大（範囲がないときは最小を最大より大きくしている）
    DirectX::SimpleMath::Vector4 FloodRect;
    float WaterY;    // 水面の高さ
    float Time;      // 揺らぎを動かす時間（秒）
    float Strength;  // 強さ（0なら計算しない）
    float Padding;
    // 水たまりの波のシミュレーションの範囲と強さ（x,y = 範囲の最小のx・z、z = 範囲の一辺、w = 強さ。0なら使わない）
    DirectX::SimpleMath::Vector4 Ripple;
    // 水面の反射の比較（SSR）で使う、プレイヤーの視点の射影行列（転置済み）
    DirectX::SimpleMath::Matrix Projection;
    // 水面の反射の方式（x = 0 反射なし、1 キューブマップ、2 SSR、3 レイ反射（普段））。「反射なし」は床の反射の強さも0にしている。
    // y = SSRの深度と前のフレームの画面が用意されているか
    DirectX::SimpleMath::Vector4 Reflection;
    // 2面の「血の手形」の異変で壁に浮かべる手形（x = 壁の表面のx、y = 高さ、z = 奥行き、w = 見え方0〜1。0なら描かない）
    // shader/waterCausticsLayout.hlsli の WATER_CAUSTICS_MAX_HANDPRINTS と同じ。
    static constexpr int MaxHandprints = SIGNAL_LOST_MAX_WALL_HANDPRINTS;
    DirectX::SimpleMath::Vector4 Handprints[MaxHandprints];
    // 水面にだけ映す人影（xyz = 足もとの位置、w = 見え方0〜1。0なら描かない。負なら天井に逆さまに張り付いた人影）
    DirectX::SimpleMath::Vector4 PuddleFigure;
    // 2面の「見えない影」の異変で、影だけを落とす人影（xyz = 足もとの位置、w = 見え方0〜1。0なら影を付けない。shader/figureShadow.hlsli）
    DirectX::SimpleMath::Vector4 UnseenFigure;
    // レイ反射で水面に映す小物の箱の最大数と、その箱（[i*3] = 中心、[i*3+1] = 半寸法、[i*3+2] = 色）。数は Reflection.z
    static constexpr int MaxReflectionProps = SIGNAL_LOST_MAX_REFLECTION_PROPS;
    // shader/waterCausticsLayout.hlsli の REFLECTION_PROP_STRIDE と同じ。
    static constexpr int ReflectionPropVectorCount = SIGNAL_LOST_REFLECTION_PROP_STRIDE;
    DirectX::SimpleMath::Vector4 ReflectionProps[MaxReflectionProps * ReflectionPropVectorCount];
    // 2面の壁の鏡に映す自分の体（xyz = 足もとの位置、w = 映すなら1）、向き（xy = 右の向きのx・z、zw = 前の向きのx・z）、
    // 動き（x = 歩く手足の振り -1〜1）。shader/mirrorPS.hlsl が光線と体の距離場で交差させている（MirrorSelf）
    DirectX::SimpleMath::Vector4 MirrorSelf;
    DirectX::SimpleMath::Vector4 MirrorSelfBasis;
    DirectX::SimpleMath::Vector4 MirrorSelfMotion;
    // 鏡の異変の、鏡にだけ映る黒い人影（xyz = 足もとの位置、w = 見え方0〜1。0なら描かない）
    DirectX::SimpleMath::Vector4 MirrorFigure;
    // プレイヤーの体が照明の光を遮って落とす影（xyz = 足もとの位置、w = 影を落とすなら1）と、
    // 向きと動き（xy = 前の向きのx・z、z = 歩く手足の振り -1〜1）。shader/figureShadow.hlsli がカプセルで影を求めている（Player）
    DirectX::SimpleMath::Vector4 PlayerBody;
    DirectX::SimpleMath::Vector4 PlayerBodyPose;
    // 水たまりのレイ反射が読む環境マップを撮った位置（xyz。w = 詰め物）。Reflection.w が1のときだけ使う（rayReflection.hlsli）
    DirectX::SimpleMath::Vector4 ReflectionProbeCenter;
    // SSRの当たりを前フレームの画像へ投影する行列と、前フレームの深度を戻す係数。
    DirectX::SimpleMath::Matrix PreviousReflectionViewProjection;
    DirectX::SimpleMath::Vector4 PreviousReflectionDepth;
    // xy = 排水跡を描く柱の x・z、z = 浸水範囲の手前の端、w = 水面の持ち上げ量（0なら無効）。
    DirectX::SimpleMath::Vector4 DrainTrace;
    // 1面の濁流が壁に残した濡れた跡（x = 濁流が届いた一番手前の z、y = 濡れた跡の高さ（床から）、z = 赤さ（0〜1）、
    // w = 跡の濃さ（0なら描かない）。南北の廊下と右の通路の壁だけに付く）
    DirectX::SimpleMath::Vector4 FloodWallStain;
};

// 長さだけでなく、HLSLが共通して読み取る先頭部と、後半の配列・行列の位置も照合する。
static_assert(sizeof(WATER_CAUSTICS_BUFFER) == 1280);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, MirrorSelf) ==
    offsetof(WATER_CAUSTICS_BUFFER, ReflectionProps) + sizeof(WATER_CAUSTICS_BUFFER::ReflectionProps));
static_assert(offsetof(WATER_CAUSTICS_BUFFER, Ripple) == 96);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, Projection) == 112);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, Handprints) == 192);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, UnseenFigure) == 272);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, ReflectionProps) == 288);
static_assert(offsetof(WATER_CAUSTICS_BUFFER, PreviousReflectionViewProjection) == 1168);

// サブセット（モデルの中で、同じマテリアルで描く部分）
struct SUBSET{
	// マテリアルの名前、インデックスの数、頂点の数、インデックスと頂点の開始位置、マテリアルの番号
	std::string MtrlName;
	unsigned int IndexNum = 0;
	unsigned int VertexNum = 0;
	unsigned int IndexBase = 0;
	unsigned int VertexBase = 0;
	unsigned int MaterialIdx= 0;
};

// マテリアル。定数バッファb4でシェーダーへ渡している（Emissionは自分で光る色、TextureEnableがFALSEならテクスチャを使わない）。
struct MATERIAL
{
	DirectX::SimpleMath::Color Ambient;
	DirectX::SimpleMath::Color Diffuse;
	DirectX::SimpleMath::Color Specular;
	DirectX::SimpleMath::Color Emission;
	float Shininess;
	BOOL TextureEnable;
	// 建物の壁（構造の壁）ならTRUE。壁の古さ（パネルの継ぎ目・ひびなど）はこの面だけに描いている。
	// 棚や配管などの小物に継ぎ目が出ないようにするための印。
	BOOL WeatheringSurface;
	// 崩れて現れる・消える度合い（0 = 元の形、1 = 消えた）。Wall::DissolveIn / DissolveOut が変えている
	float Dissolve;
	// PBR（金属・粗さの方式。shader/pbrLighting.hlsli）。Metallic は金属らしさ（0 = 金属でない、1 = 金属。金属は色がそのまま映り込みの色になる）。
	// Roughness は表面の粗さ（0.045〜1）。0 は指定なしで、Shininess（光沢の強さ）から換算している。
	float Metallic;
	float Roughness;
	// 貼る細かい凹凸の画像の種類（SIGNAL_LOST_SURFACE_KIND_*。0 は自動：金属なら鉄、建物の壁ならコンクリート、ほかは貼らない）。
	// 木箱・机・扉は木、天井の照明の本体は塗装（配置ファイルの color の surface、Door.cpp・CeilingLight.cpp）
	float SurfaceKind;
	float PbrPadding;


};
//-----------------------------------------------------------------------------
// Direct3D 11のデバイス・スワップチェーン・共通の描画の状態と、全シェーダー共通の定数バッファ
// （行列b0〜b2、ライトb3、マテリアルb4、UV b5、デバッグ表示b7、部屋の角の暗がりb11）を管理する静的クラス。
//-----------------------------------------------------------------------------
class Renderer
{
private:

	// 使えたDirect3Dの機能レベル
	static D3D_FEATURE_LEVEL       m_FeatureLevel;

	// デバイス、デバイスコンテキスト、スワップチェーン、バックバッファの描画先、深度バッファ
	static Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
	static Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pDeviceContext;
	static Microsoft::WRL::ComPtr<IDXGISwapChain> m_pSwapChain;
	static Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pRenderTargetView;
	static Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_pDepthStencilView;
	static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pDepthShaderResourceView;
	// スワップチェーンのバックバッファの描画先（m_pRenderTargetView は、本描画の間だけHDRの描画先を指す）
	static Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pSwapChainRenderTargetView;
	// 本描画のHDRの描き先（1を超える明るさを残す16ビットの浮動小数点）。画面効果の最後のトーンマッピングで、バックバッファへ移す
	static Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pSceneHdrTexture;
	static Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pSceneHdrRenderTargetView;
	static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pSceneHdrShaderResourceView;

	// ワールド・ビュー・射影の行列の定数バッファ
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pWorldBuffer;
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pViewBuffer;
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pProjectionBuffer;

	// ライトとデバッグ表示の定数バッファ
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pLightBuffer;
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pDebugViewBuffer;
	// デバッグ表示と壁の古さは同じ定数バッファにあるため、片方だけ変えるときのために中身を覚えている。
	static DEBUG_VIEW_BUFFER m_DebugView;
	// 覚えている中身を定数バッファへ送っている
	static void UploadDebugViewBuffer();
	// 部屋の角の暗がりとマテリアルの定数バッファ、今のライト、ライトの計算をするか
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pRoomOcclusionBuffer;
	// 送った部屋の形の写しと、送り直すたびに増える番号（DDGI がプローブの格子を作り直すかの判断に使う）
	static ROOM_OCCLUSION_BUFFER m_RoomOcclusion;
	static unsigned int m_RoomOcclusionVersion;
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pWaterCausticsBuffer;
	static WATER_CAUSTICS_BUFFER m_WaterCaustics;
	// 計測モード（--figures）で、水たまりの人影と見えない影を決めた位置に置き続けるか、その足もとの位置
	static bool m_FigureOverride;
	static DirectX::SimpleMath::Vector3 m_PuddleFigureOverride;
	static DirectX::SimpleMath::Vector3 m_UnseenFigureOverride;
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pMaterialBuffer;
	static LIGHT m_Light;

	// UVの行列の定数バッファ
	static Microsoft::WRL::ComPtr<ID3D11Buffer> m_pTextureBuffer;

	// 深度の書き込みあり・なしの状態
	static Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStateEnable;
	static Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStateDisable;

	// ブレンドの状態（EBlendStateの数だけ）
	static Microsoft::WRL::ComPtr<ID3D11BlendState>
		m_pBlendState[MAX_BLENDSTATE];

	// バックバッファの描画先と深度バッファを作っている
	static HRESULT CreateRenderAndDepthResources();
	// 初期化の段階（Init から順に呼んでいる）：デバイスとスワップチェーン、ビューポート、描画の状態、ブレンドの状態、定数バッファ
	static HRESULT CreateDeviceAndSwapChain();
	static void SetFullViewport();
	static HRESULT CreatePipelineStates();
	static HRESULT CreateBlendStates();
	static HRESULT CreateConstantBuffers();

public:

	// デバイスと共通の資源を作る／解放する
	static HRESULT Init();
	static void Uninit();
	// 描画に使う高性能なGPUが内蔵GPU（専用のビデオメモリをほとんど持たないもの）ならtrueを返している。
	// 描画解像度の「自動」を決めるため、Initより前（ウィンドウを作る前）に呼べるようにしている。
	static bool IsHighPerformanceAdapterIntegrated();
	// バックバッファと深度バッファを消し、本描画の描画先にしている。
	static void DrawStart();
	// 描いた画面を表示している。通常プレイの周期は Application で決める。
	static void DrawEnd();

	// falseでも深度テストは続け、深度の書き込みだけを止めている（半透明・加算合成の描画用）。
	static void SetDepthEnable(bool Enable);

	// HUDなどの2D描画用に、左上を原点とする画素単位の行列を設定している。
	static void SetWorldViewProjection2D();
	// 幅width・高さheightの座標系を、画面全体に対応させている（HUDのキャンバス用）。
	static void SetWorldViewProjection2D(float width, float height);
	// 行列はシェーダーの mul(v, M) に合わせて、転置してからGPUへ送っている。
	static void SetWorldMatrix(DirectX::SimpleMath::Matrix* WorldMatrix);
	static void SetViewMatrix(DirectX::SimpleMath::Matrix* ViewMatrix);
	static void SetProjectionMatrix(DirectX::SimpleMath::Matrix* ProjectionMatrix);

	// デバイスとデバイスコンテキストを返している
	static ID3D11Device* GetDevice( void ){ return m_pDevice.Get(); }
	static ID3D11DeviceContext* GetDeviceContext( void ){ return m_pDeviceContext.Get(); }

	// 新しい.csoがあればそれを読み、なければ（または古ければ）.hlslを実行時にコンパイルして.csoに保存している。
	static HRESULT CompileShader(
		const char* szFileName,
		LPCSTR szEntryPoint,
		LPCSTR szShaderModel,
		std::vector<unsigned char>& shaderObject, bool* loadedFromCache = nullptr, bool forceSource = false);
	// フォルダの中のシェーダー（名前の最後が VS・PS・CS の.hlsl）を、まとめて.csoへコンパイルしている（ビルド時に使う）。
	// 失敗したシェーダーがあればfalseを返し、errorsにコンパイラーのエラーを入れている
	static bool PrecompileShaders(const std::filesystem::path& folder, std::string& errors);
	// 頂点シェーダー（と入力レイアウト）、ピクセルシェーダーを作っている
	static HRESULT CreateVertexShader(ID3D11VertexShader** ppVertexShader, ID3D11InputLayout** ppVertexLayout, D3D11_INPUT_ELEMENT_DESC* pLayout, unsigned int numElements, const char* szFileName);
	static HRESULT CreatePixelShader(ID3D11PixelShader** PixelShader, const char* FileName);
	static HRESULT CreateComputeShader(ID3D11ComputeShader** shader, const char* fileName);

	// インデックスバッファを作っている
	static bool CreateIndexBuffer(unsigned int indexnum, void* indexdata, ID3D11Buffer** pIndexBuffer);
	// CPUから毎フレーム書き換える頂点バッファ（DYNAMIC）を作っている。
	static bool CreateVertexBufferWrite(unsigned int stride, unsigned int vertexnum, void* vertexdata, ID3D11Buffer** pVertexBuffer);

	// 定数バッファを作っている（UpdateSubresourceで書き換える）
	[[nodiscard]] static bool CreateConstantBuffer(unsigned int bytesize, ID3D11Buffer** pConstantBuffer);
	static void CreateRequiredConstantBuffer(unsigned int bytesize, ID3D11Buffer** buffer, const char* purpose);
	// CPUからMapで書き換える定数バッファ（DYNAMIC）を作っている。

	// 懐中電灯と環境光を設定している。懐中電灯の点灯は FlashlightEnabled で切り替える。
	static void SetLight(LIGHT Light);
	static LIGHT GetLight() { return m_Light; }
	// デバッグ用のシェーダーの表示（法線・光源のタイルなど）を切り替えている。0で普段の表示。
	static void SetDebugViewMode(
		int mode, float wallDampStrength = 1.0f);
	static int GetDebugViewMode() { return m_DebugView.Mode; }
	// 壁の古さ（0〜1）と、それに混ぜるホラーの跡（血の手形・引っかき傷・血の垂れ跡）の濃さ（0〜1）を設定している。
	// 古さが0なら前と同じ見た目のまま。
	static void SetWallWeathering(float weathering, float horrorMarks = 1.0f);
	// 2面の周回の深さ（0〜1）を設定している。0ならこれまでと同じ色調と霧
	static void SetLoopDepth(float depth);
	// 1面の部屋の腐り具合（0〜1）を設定している（変わらなければ送り直さない）
	static void SetRoomDecay(float decay);
	// 霧の倍率（0〜、1 で本編と同じ）を設定している：距離の霧・床の近くの霧・流れるもや・光の筋（変わらなければ送り直さない）
	static void SetFogTuning(float distanceFog, float heightFog, float mist, float lightShafts);
	// コンクリート・鉄・木・塗装に貼る細かい凹凸の強さ（0〜、1 で本編と同じ）を設定している（変わらなければ送り直さない）
	static void SetSurfaceDetailTuning(float concrete, float metal, float wood, float paint);
	// 外の森の雨で岩・樹皮・研究所の外壁が濡れる強さ（0〜1）と、水の筋を流す時間（秒）を設定している。0なら濡らさない
	static void SetRainWetness(float wetness, float time);
	// 部屋の角の暗がりに使う壁の形と、床・天井の高さを設定している。boxCount が0なら暗がりを付けない。
	static void SetRoomOcclusion(
		const DirectX::SimpleMath::Vector4* boxes, unsigned int boxCount,
		float floorY, float ceilingY, float strength);
	// 音で輪郭が浮かぶ部屋の音の輪を、部屋の形と同じ b11 に書き換えている（xyz = 音が出た所、w = 半径。strengths は0〜1）。
	// 部屋の形は変えないので、送り直した回数（DDGI が光線を当て直す合図）は増やさない。count 個より後ろは強さ0にする
	static void SetEchoPulses(
		const DirectX::SimpleMath::Vector4* pulses, const float* strengths, unsigned int count);
	// 今の部屋の形（壁の長方形・床と天井の高さ）と、その定数バッファ（b11）、送り直した回数を返している（DDGI が光線を当てる形に使う）
	static const ROOM_OCCLUSION_BUFFER& GetRoomOcclusion() { return m_RoomOcclusion; }
	static ID3D11Buffer* GetRoomOcclusionBuffer() { return m_pRoomOcclusionBuffer.Get(); }
	static unsigned int GetRoomOcclusionVersion() { return m_RoomOcclusionVersion; }
	// 浸水した範囲の水面で跳ね返った懐中電灯の光が、壁や天井に揺らいで映る効果の値を設定している。strengthが0なら計算しない。
	static void SetWaterCaustics(
		const DirectX::SimpleMath::Vector4& floodRect, float waterY, float time, float strength,
		const DirectX::SimpleMath::Vector4& drainTrace = DirectX::SimpleMath::Vector4::Zero);
	// 水面の光の揺らぎで使う、プレイヤーの視点のビュー行列を設定している（毎フレーム、描画の最初に呼ぶ）
	static void SetWaterCausticsView(const DirectX::SimpleMath::Matrix& view);
	// 1面の濁流が壁に残した濡れた跡（x = 届いた一番手前の z、y = 床からの高さ、z = 赤さ、w = 濃さ。0なら描かない）
	static void SetFloodWallStain(const DirectX::SimpleMath::Vector4& stain);
	// 水たまりの波のシミュレーションの高さのテクスチャ（t9）と、その範囲・強さを、床と壁のシェーダーへ渡している。strengthが0なら使わない。
	static void SetWaterRipples(ID3D11ShaderResourceView* heightTexture,
		const DirectX::SimpleMath::Vector2& origin, float worldSize, float strength);
	// 水面の反射の方式（0 反射なし、1 キューブマップ、2 SSR、3 レイ反射）と、SSRで使うプレイヤーの視点の射影行列を、床と鏡のシェーダーへ渡している。
	// 水たまりのレイ反射で、画面の外の物を環境マップ（t14）から読めるか（6面とも撮れているとき true）と、環境マップを撮った位置
	static void SetReflectionEnvironment(bool available, const DirectX::SimpleMath::Vector3& captureCenter);
	static void SetReflectionMode(int mode, const DirectX::SimpleMath::Matrix& projection);
	// 対応する色と深度を用意した本描画だけ、SSRで前のフレームを参照する。
	static void SetReflectionHistory(const DirectX::SimpleMath::Matrix& viewProjection,
		const DirectX::SimpleMath::Vector4& depth);
	// 2面の「血の手形」の異変で壁に浮かべる手形（最大4つ。x = 壁の表面のx、y = 高さ、z = 奥行き、w = 見え方）を、壁のシェーダーへ渡している。countが0なら描かない
	static void SetWallHandprints(const DirectX::SimpleMath::Vector4* handprints, int count);
	// 水面にだけ映す人影の足もとの位置と見え方（0〜1。0なら描かない）を、床のシェーダーへ渡している。
	// 2面の「水たまり」の異変は床に立つ人影、hanging が true なら1面の西棟の天井に逆さまに張り付いた人影（足もとが天井）
	static void SetPuddleFigure(const DirectX::SimpleMath::Vector3& footPosition, float visibility, bool hanging = false);
	// 2面の「見えない影」の異変で、影だけを落とす人影の足もとの位置と見え方（0〜1。0なら影を付けない）を、壁と床のシェーダーへ渡している
	static void SetUnseenFigure(const DirectX::SimpleMath::Vector3& footPosition, float visibility);
	// 今の見えない影の人影（xyz = 足もと、w = 見え方）。光の筋の Compute Shader にも同じ人影の影を落とすために渡している
	static DirectX::SimpleMath::Vector4 GetUnseenFigure() { return m_WaterCaustics.UnseenFigure; }
	// 計測モード（--figures）用：異変の進行に関係なく、2つの人影を指定した位置に見え方1で置き続けている（人影の描画の重さを測るため）
	static void SetFigureOverride(bool enabled,
		const DirectX::SimpleMath::Vector3& puddleFoot, const DirectX::SimpleMath::Vector3& unseenFoot);
	// レイ反射で水面に映す小物の箱（props は1個につき 中心・半分の大きさ・色 の3つ。最初の2つの w に扉の幅方向を入れる。最大 MaxReflectionProps 個）を、床のシェーダーへ渡している
	static void SetReflectionProps(const DirectX::SimpleMath::Vector4* props, int count);
	// 2面の壁の鏡に映す自分の体（足もとの位置・右と前の向き・歩く手足の振り -1〜1・映すか）を、鏡のシェーダーへ渡している（MirrorSelf）
	static void SetMirrorSelf(const DirectX::SimpleMath::Vector3& footPosition, const DirectX::SimpleMath::Vector3& right,
		const DirectX::SimpleMath::Vector3& forward, float swing, bool visible);
	// 鏡の異変の、鏡にだけ映る黒い人影の足もとの位置と見え方（0〜1。0なら描かない）を、鏡のシェーダーへ渡している
	static void SetMirrorFigure(const DirectX::SimpleMath::Vector3& footPosition, float visibility);
	// プレイヤーの体の位置・向き・手足の振りをb12へ設定している（壁と床のシェーダーが、体が照明を遮る影を付ける）
	static void SetPlayerBody(const DirectX::SimpleMath::Vector3& footPosition, const DirectX::SimpleMath::Vector3& forward,
		float swing, bool castsShadow);
	// ライトの計算をするかを切り替える・返している
	// マテリアルを直接設定している
	static void SetMaterial(MATERIAL Material);
	// テクスチャのUVを拡大・移動する行列を設定している（スプライトの切り出し用）。
	static void SetUV(float u, float v, float uw, float vh);

	// バックバッファの描画先と深度バッファを返している
	static ID3D11RenderTargetView* GetBackBufferRTV()
	{
		return m_pRenderTargetView.Get();
	}

	static ID3D11DepthStencilView* GetDepthStencilView()
	{
		return m_pDepthStencilView.Get();
	}

	// 深度バッファを読み取るビュー（深度バッファとして設定している間は読めないため、外してから使う）
	static ID3D11ShaderResourceView* GetDepthShaderResourceView()
	{
		return m_pDepthShaderResourceView.Get();
	}

	// 本描画のHDRの描き先の形式（画面効果が取り込む画像も同じ形式にしている）
	static constexpr DXGI_FORMAT SceneHdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
	// 本描画の間、描画先（GetBackBufferRTV・SetBackBufferRenderTarget）をHDRの描き先にしている（DrawStartが呼ぶ）
	static void BeginHdrScene();
	// 描画先をスワップチェーンのバックバッファに戻している（トーンマッピングの直前。この後のHUDは、そのままバックバッファへ描く）
	static void EndHdrScene();
	// HDRの描き先を読むビュー（トーンマッピングの入力）
	static ID3D11ShaderResourceView* GetSceneHdrSRV()
	{
		return m_pSceneHdrShaderResourceView.Get();
	}

	// 画面以外へ描いた後、描画先をバックバッファへ戻している。
	static void SetBackBufferRenderTarget();



	// 合成のしかたを切り替えている（EBlendState: なし・半透明・加算・減算）。
	static void SetBlendState(int nBlendState)
	{
		if (nBlendState >= 0 && nBlendState < MAX_BLENDSTATE) {
			float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			// MSAAのサンプルを除外せず、すべてにブレンドを適用する。
			constexpr UINT AllSamplesMask = 0xffffffffu;
			m_pDeviceContext->OMSetBlendState(
				m_pBlendState[nBlendState].Get(), blendFactor, AllSamplesMask);
		}
	}
	
};
