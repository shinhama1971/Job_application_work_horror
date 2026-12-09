// ============================================================================
// シェーダーの部品: 壁・天井・小物（litTexturePS.hlsl）の入力と、main より前に決めている値と関数。
// テクスチャとサンプラー、使う部品の読み込み、異変の手形、頂点シェーダーから受け取る値（LIT_PS_IN）、
// 汚れ・水の跡・照明の強さなどの値。litTexturePS.hlsl の先頭から、順番を変えずに移した（コンパイル結果は移す前と同じ）。
// ・litTexturePS.hlsl と、その部品（litTextureStages.hlsli・wallSurface.hlsli）の両方から読み込む。部品のファイルだけを
//   開いたときも、Visual Studio の IntelliSense が名前を見つけられるようにするため。
// ・肖像画・時計・扉・岩・樹皮・外壁・印刷物のシェーダーが litTexturePS.hlsl を読む前に決めた #define は、ここの #if でも同じに働く。
// ============================================================================

#ifndef SIGNAL_LOST_LIT_TEXTURE_SHARED_HLSLI
#define SIGNAL_LOST_LIT_TEXTURE_SHARED_HLSLI
#include "common.hlsl"

// テクスチャ（t0）とサンプラー（s0）
Texture2D g_Texture : register(t0);
#include "samplerState.hlsli"
#include "flashlightShadow.hlsli"
#include "pointShadow.hlsli"


#include "fastNoise.hlsli"
#include "horrorMarks.hlsli"
#include "flashlightLighting.hlsli"
#include "pbrLighting.hlsli"
#include "waterCaustics.hlsli"
#include "roomOcclusion.hlsli"
#include "echoPulse.hlsli"
#include "screenAmbientOcclusion.hlsli"
#include "surfaceDetail.hlsli"
#include "surfaceTextures.hlsli"
#if defined(PORTRAIT_SURFACE)
#include "portraitPainting.hlsli"
#endif
#if defined(CLOCK_SURFACE)
#include "clockFace.hlsli"
#endif
#if defined(DOOR_SURFACE)
#include "doorPainting.hlsli"
#endif
#if defined(ROCK_SURFACE)
#include "rockSurface.hlsli"
#endif
#if defined(BARK_SURFACE)
#include "barkSurface.hlsli"
#endif
#if defined(FACADE_SURFACE)
#include "facadeSurface.hlsli"
#endif
#if defined(ROCK_SURFACE) || defined(BARK_SURFACE) || defined(FACADE_SURFACE)
#include "forestWetness.hlsli"
#endif

// --- 2面の「血の手形」の異変の値
// 手形の数（WallHandprints の数）、画素の大きさの下限（0で割らないため）
static const float MIN_PIXEL_FOOTPRINT = 0.0001f;
// 手形の壁の面とみなす範囲：x の離れ具合と、法線の x の大きさ
static const float HANDPRINT_SURFACE_DEPTH = 0.6f;
static const float HANDPRINT_SURFACE_NORMAL = 0.7f;
// 手形ごとの傾き：番号の中心と、1つあたりの角度（ラジアン）。手形の大きさ（座標を割る値）
static const float HANDPRINT_TILT_CENTER = 1.5f;
static const float HANDPRINT_TILT_STEP = 0.18f;
static const float HANDPRINT_SCALE = 1.25f;
// 手のひらの下の引きずった跡：横の幅（消え始め・消えきる）、下へ伸びる長さ、横の縞の細かさ、濃さ
static const float HANDPRINT_DRAG_EDGE_START = 1.4f;
static const float HANDPRINT_DRAG_EDGE_END = 1.9f;
static const float HANDPRINT_DRAG_LENGTH = 5.0f;
static const float HANDPRINT_DRAG_STRIPES = 7.0f;
static const float HANDPRINT_DRAG_STRENGTH = 0.6f;
// にじみ：最低の濃さとむらの幅、むらの細かさ、手形ごとのずらし
static const float HANDPRINT_SMUDGE_BASE = 0.6f;
static const float HANDPRINT_SMUDGE_RANGE = 0.4f;
static const float HANDPRINT_SMUDGE_SCALE = 0.8f;
static const float HANDPRINT_SMUDGE_SEED_STEP = 13.0f;

// 2面の「血の手形」の異変：Stage2Scene が渡した手形（WallHandprints）を、その壁の面に描き、濃さ（0〜1）を返している。
// 形は1面の壁の血の跡と同じ式（HorrorHandprint）。見え方（w）で少しずつ浮かぶ。
float GetAnomalyHandprint(float3 worldPosition, float3 worldNormal)
{
    // 1画素がワールドで何単位か（手形の縁のぼかしに使う。分岐の外で求めている）
    const float footprint = max(length(fwidth(worldPosition.zy)), MIN_PIXEL_FOOTPRINT);
    float mask = 0.0f;
    [unroll]
    for (int index = 0; index < WATER_CAUSTICS_MAX_HANDPRINTS; ++index)
    {
        const float4 print = WallHandprints[index];
        // 浮かんでいない手形と、その手形の壁の面ではない所（x が離れている・壁の向きではない）は描かない
        if (print.w <= 0.0f || abs(worldPosition.x - print.x) > HANDPRINT_SURFACE_DEPTH || abs(worldNormal.x) < HANDPRINT_SURFACE_NORMAL)
        {
            continue;
        }
        // 壁を正面から見たときの右向きを横の軸にし（右の壁は+z、左の壁は-z）、手形ごとに少し傾けている
        const float side = print.x > 0.0f ? 1.0f : -1.0f;
        const float2 local = float2((worldPosition.z - print.z) * side, worldPosition.y - print.y);
        const float angle = (float(index) - HANDPRINT_TILT_CENTER) * HANDPRINT_TILT_STEP;
        const float2x2 rotation = float2x2(cos(angle), -sin(angle), sin(angle), cos(angle));
        const float2 handPoint = mul(rotation, local) / HANDPRINT_SCALE;
        const float hand = HorrorHandprint(handPoint, ((uint(index) & 1u) == 0u) ? 1.0f : -1.0f, footprint / HANDPRINT_SCALE);
        // 手のひらの下へ、少し引きずった跡
        const float drag = (1.0f - smoothstep(HANDPRINT_DRAG_EDGE_START, HANDPRINT_DRAG_EDGE_END, abs(handPoint.x))) * step(handPoint.y, 0.0f) *
            (1.0f - saturate(-handPoint.y / HANDPRINT_DRAG_LENGTH)) * (0.5f + 0.5f * sin(handPoint.x * HANDPRINT_DRAG_STRIPES)) * HANDPRINT_DRAG_STRENGTH;
        const float smudge = HANDPRINT_SMUDGE_BASE + HANDPRINT_SMUDGE_RANGE * FastValueNoise(local * HANDPRINT_SMUDGE_SCALE + float(index) * HANDPRINT_SMUDGE_SEED_STEP);
        mask = max(mask, max(hand, drag) * smudge * print.w);
    }
    return mask;
}

// 頂点シェーダー（litTextureVS）から受け取る値（反射の座標は使わないので省いている）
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
#if defined(BREATHING_WALL_SURFACE)
    float3 restPosition : TEXCOORD7;
    float3 restNormal : TEXCOORD8;
#endif
};


#include "wallSurface.hlsli"

// ホラー向けの色調と、遠くの闇の色（wetFloorPSと共通。horrorGrade.hlsli）
#include "horrorGrade.hlsli"
#include "horrorMist.hlsli"
#include "figureShadow.hlsli"
#include "toneMapping.hlsli"


// --- 画素の色の計算（main）の値
// 計算で描く絵の、普段のマテリアルの色（C++ の Stage2Layout と同じ値。異変で変わった色は、この色との比で掛ける）
static const float3 PORTRAIT_BASE_DIFFUSE = float3(SIGNAL_LOST_PORTRAIT_BASE_RGB);
static const float3 CLOCK_BASE_DIFFUSE = float3(SIGNAL_LOST_CLOCK_BASE_RGB);
static const float3 DOOR_BASE_DIFFUSE = float3(SIGNAL_LOST_FALSE_DOOR_BASE_RGB);
// 崩れて現れる・消える物：ノイズの細かさ、3つのノイズ（ずらし・細かさ・割合）、しきい値の広げ方、燃える縁の幅
static const float DISSOLVE_NOISE_SCALE = 0.55f;
static const float DISSOLVE_DEPTH_SKEW = 0.37f;
static const float DISSOLVE_WEIGHT_A = 0.55f;
static const float DISSOLVE_SCALE_B = 2.3f;
static const float DISSOLVE_SEED_B = 7.0f;
static const float DISSOLVE_WEIGHT_B = 0.30f;
static const float DISSOLVE_SCALE_C = 5.1f;
static const float DISSOLVE_SEED_C = 3.0f;
static const float DISSOLVE_WEIGHT_C = 0.15f;
static const float DISSOLVE_THRESHOLD_SCALE = 1.08f;
static const float DISSOLVE_THRESHOLD_OFFSET = 0.04f;
static const float DISSOLVE_EDGE_WIDTH = 0.07f;
// 崩れている縁：焦げて黒ずむ量、燃える赤い光の色と強さ
static const float DISSOLVE_CHAR_DARKEN = 0.55f;
static const float3 DISSOLVE_GLOW_COLOR = float3(0.95f, 0.34f, 0.07f);
static const float DISSOLVE_GLOW_STRENGTH = 1.5f;
// 光る色の強さを平均で求める重みと、光らない面とみなす強さ
static const float3 AVERAGE_WEIGHTS = float3(0.3333f, 0.3333f, 0.3333f);
static const float EMISSION_EPSILON = 0.001f;
// 外の森の材質の雨の濡れ：水の筋の列の細かさ（岩・樹皮・外壁）、水の筋を凹凸に足す量、凹凸の強さ
static const float ROCK_RAIN_COLUMN_SCALE = 0.9f;
static const float BARK_RAIN_COLUMN_SCALE = 1.6f;
static const float FACADE_RAIN_COLUMN_SCALE = 0.7f;
static const float RIVULET_HEIGHT = 0.12f;
static const float FACADE_RIVULET_HEIGHT = 0.10f;
static const float ROCK_BUMP_STRENGTH = 0.85f;
static const float BARK_BUMP_STRENGTH = 1.10f;
static const float FACADE_BUMP_STRENGTH = 0.9f;
// 建物の汚れ：暗くする量、くすんだ緑の色と混ぜ方
static const float GRIME_DARKEN = 0.22f;
static const float3 GRIME_TINT = float3(0.72f, 0.80f, 0.69f);
static const float GRIME_TINT_BLEND = 0.20f;
// 壁の古さ：奥の暗さの効き方、湿りの光沢に足す割合。水の筋で暗くする量
static const float AGEING_CAVITY_DARKEN = 0.55f;
static const float AGEING_DAMP_WETNESS = 0.8f;
static const float TRICKLE_DARKEN = 0.30f;
// 水が引いた柱の根元の湿り：横を向いた面とみなす法線の y、柱からの範囲、水位からの高さの上限、
// 水が引いてから湿りが出きる距離、湿りの上端（最低＋むら）とむらの細かさ、帯の下端（出始め・出きる）と上端のぼかし、色と光沢
static const float DRAIN_SIDE_NORMAL_LIMIT = 0.2f;
static const float DRAIN_COLUMN_HALF_WIDTH = 5.2f;
static const float DRAIN_MAX_HEIGHT = 7.5f;
static const float DRAIN_EXPOSE_DISTANCE = 3.0f;
static const float DRAIN_DAMP_TOP = 4.7f;
static const float DRAIN_DAMP_TOP_RANGE = 1.5f;
static const float DRAIN_DAMP_NOISE_SCALE = 0.55f;
static const float DRAIN_BAND_BOTTOM_START = -0.1f;
static const float DRAIN_BAND_BOTTOM_END = 0.5f;
static const float DRAIN_BAND_TOP_BLUR = 0.9f;
static const float3 DRAIN_DAMP_COLOR = float3(0.51f, 0.56f, 0.55f);
static const float DRAIN_DAMP_WETNESS = 0.50f;
// 1面の濁流が壁に残した濡れた跡：跡が付く範囲（南北の廊下の両側の壁と、右の通路の壁。少し外まで含める）、
// 跡の上端の高さのむら（基本の割合・むらの幅・むらの細かさ）と、上端のぼかし・水が上がりきった所の線、
// 跡の色（暗い湿り → 赤い水の色）と、濡れ具合
static const float FLOOD_STAIN_CORRIDOR_HALF_X = 46.0f;
static const float FLOOD_STAIN_CORRIDOR_END_Z = 276.0f;
static const float FLOOD_STAIN_INLET_MIN_X = 44.0f;
static const float FLOOD_STAIN_INLET_MAX_X = 112.0f;
static const float FLOOD_STAIN_INLET_MIN_Z = 236.0f;
static const float FLOOD_STAIN_INLET_MAX_Z = 274.0f;
static const float FLOOD_STAIN_TOP_BASE = 0.72f;
static const float FLOOD_STAIN_TOP_RANGE = 0.45f;
static const float FLOOD_STAIN_NOISE_SCALE = 0.09f;
static const float FLOOD_STAIN_TOP_BLUR = 2.5f;
static const float FLOOD_STAIN_TIDE_FALLOFF = 1.6f;
static const float FLOOD_STAIN_TIDE_DARKEN = 0.35f;
static const float3 FLOOD_STAIN_DAMP_COLOR = float3(0.38f, 0.36f, 0.35f);
static const float3 FLOOD_STAIN_RED_COLOR = float3(0.28f, 0.07f, 0.06f);
static const float FLOOD_STAIN_WETNESS = 0.45f;
// 2面の血の手形の異変：血の色と混ぜ方、濡れた光沢
static const float3 ANOMALY_BLOOD_COLOR = float3(0.85f, 0.05f, 0.04f);
static const float ANOMALY_BLOOD_BLEND = 0.92f;
static const float ANOMALY_BLOOD_WETNESS = 0.9f;
// 凹凸の強さ：建物の壁（古さで強める量）と小物（塗装した扉や家具は平らに近く、壁の約半分）、金属の錆の凹凸の効き方。
// 強すぎると、懐中電灯の光で壁が波打ち、金属の扉が叩いたように見えて、本物の打ちっぱなしのコンクリートや塗装した扉に見えなくなる
static const float BUILDING_BUMP_STRENGTH = 0.45f;
static const float BUILDING_BUMP_WEATHERING = 0.8f;
static const float PROP_BUMP_STRENGTH = 0.25f;
static const float RUST_HEIGHT_SCALE = 0.15f;
// 点光源：範囲と距離の下限（0で割らないため）、なだらかな当たり方（最低＋当たり方の割合）、横へ残す光の量
static const float LIGHT_EPSILON = 0.001f;
static const float SOFT_LAMBERT_BASE = 0.20f;
static const float SOFT_LAMBERT_RANGE = 0.80f;
static const float FIXTURE_SIDE_LIGHT = 0.22f;
// 懐中電灯に掛ける部屋の角の暗がりの割合
static const float FLASHLIGHT_ROOM_OCCLUSION = 0.4f;
// 技術デモで PBR を止める印（PointShadowOptions.y が 0 か 1）を見るしきい値
#define PBR_DISABLED_THRESHOLD 0.5f

#endif
