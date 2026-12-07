// ============================================================================
// 共通の処理: 床の近くに溜まり、部屋全体にも薄く漂って、ゆっくり流れる霧（壁・天井・小物の litTexturePS と、床の wetFloorPS で共通）。
// 主な技術: 高さで薄くなる霧の、視線に沿った量の解析的な積分、時間で流れる2層のノイズ（霧の濃淡・筋）、
//           懐中電灯の円錐の中だけ霧が光る散乱（懐中電灯は目の位置にあるので、視線の方向の光の強さを霧全体に使える）
//           天井の照明から下へ広がる光の筋（視線が光の届く球を通る区間だけを、少ない点で調べて足す）
// waterCaustics.hlsli（プレイヤーのビュー行列と時間）・flashlightLighting.hlsli・fastNoise.hlsli の後に読み込んでいる。
//
// ・懐中電灯の外では、霧は闇とほとんど同じ色で、遠くと足元をぼかすだけにしている。
// ・懐中電灯を向けると、光の円錐の中の霧が白く浮かび上がり、霧の流れが見える。
// ============================================================================
#ifndef HORROR_MIST_INCLUDED
#define HORROR_MIST_INCLUDED
#include "renderingConfig.hlsli"
// 懐中電灯と環境光・点光源の一覧（common.hlsl）、懐中電灯の光の形（flashlightLighting.hlsli）、プレイヤーのビュー行列と時間（waterCaustics.hlsli）。
// このファイルだけを開いても読めるように読み込んでいる（どれも二重には読まない）
#include "common.hlsl"
#include "flashlightLighting.hlsli"
#include "waterCaustics.hlsli"

// ノイズの関数（FastValueNoise・FastHash21）。読み込む側の順番に頼らず、この部品だけでも読めるようにしている
#include "fastNoise.hlsli"
#include "lightShaftSegment.hlsli"

// 床の高さ、霧が薄くなる高さ（この高さ上がるごとに約1/3）、濃さ
#define MIST_HEIGHT_SCALE 13.0f
#define MIST_DENSITY 0.011f
// 部屋全体に漂う薄い霧の濃さ（サイレントヒルのように、懐中電灯を向けた先が白くかすみ、遠くまで見通せない）。濃すぎると部屋全体が乳白色に濁り、壁や床の質感が見えなくなるので、見通しを少し残している
#define MIST_AIR_DENSITY 0.0016f

// 2面の周回が深いときは霧を濃くし、非常灯の色を散乱に足す。
static const float MIST_LOOP_DENSITY_GAIN = 0.85f;
static const float3 MIST_UNLIT_TINT = float3(0.012f, 0.015f, 0.015f);
static const float MIST_AMBIENT_LIGHT_BLEND = 0.035f;
static const float MIST_SURROUNDING_LIGHT_BLEND = 0.10f;
static const float3 MIST_DEEP_LOOP_TINT = float3(1.25f, 0.55f, 0.50f);
static const float3 MIST_DEEP_LOOP_RED_LIFT = float3(0.010f, 0.0f, 0.0f);

// 懐中電灯が届くほど霧で散乱する光を強め、光の円の外側の弱い成分も加える。
static const float MIST_FLASHLIGHT_SPILL_SCALE = 0.8f;
static const float MIST_FLASHLIGHT_BASE_SCATTER = 0.06f;
static const float MIST_FLASHLIGHT_REACH_SCATTER = 0.15f;

// プレイヤーの目の位置（ビュー行列から求めている。ビュー = 回転R と 移動t で、目の位置 = -t・Rの転置）
float3 GetMistEyePosition()
{
    return -mul((float3x3)CausticView, CausticView[3].xyz);
}

// 霧を重ねた色を返している。viewPosition はビュー空間の位置（懐中電灯の円錐の向きを求めるのに使う）。
// surroundingLight はその面が受けている光（天井の電球や非常灯）で、霧がその光を受けて色づく（電球のまわりが暖かくかすむ）
// カメラ直近は霧を省き、高さがほぼ一定の視線は積分の極限値を使う。
#define MIST_MIN_VIEW_DISTANCE 0.5f
#define MIST_INTEGRAL_HEIGHT_EPSILON 0.001f

// 霧のかたまりと細い筋のノイズを、異なる密度・流速で重ねる。
#define MIST_SAMPLE_VIEW_FRACTION 0.65f
#define MIST_FLOW_X 1.10f
#define MIST_FLOW_Z 0.45f
#define MIST_BROAD_NOISE_SCALE 0.022f
#define MIST_BROAD_FLOW_SCALE 0.020f
#define MIST_WISP_NOISE_X 0.060f
#define MIST_WISP_NOISE_Z 0.030f
#define MIST_WISP_FLOW_X 0.045f
#define MIST_WISP_FLOW_Z 0.040f
#define MIST_WISP_SEED 7.0f
#define MIST_NOISE_BASE_DENSITY 0.35f
#define MIST_BROAD_NOISE_WEIGHT 0.95f
#define MIST_WISP_NOISE_WEIGHT 0.55f
// 霧の色を照らすときに0で割らないための下限
#define MIST_MIN_DIVISOR 0.001f

float3 ApplyHorrorMist(float3 color, float3 worldPosition, float3 viewPosition, float3 surroundingLight)
{
#if !SIGNAL_LOST_FOG_ENABLED
    // 【実験】霧を消しているときは、流れるもやを重ねない
    return color;
#endif
    const float3 eye = GetMistEyePosition();
    const float3 toPixel = worldPosition - eye;
    const float distance = length(toPixel);
    if (distance < MIST_MIN_VIEW_DISTANCE)
    {
        return color;
    }

    // 視線に沿って、高さで薄くなる霧の量を積分している（exp の高さの式は、視線の高さの変化で割れば解ける）
    const float heightEye = (eye.y - SCENE_BASE_FLOOR_Y) / MIST_HEIGHT_SCALE;
    const float heightPixel = (worldPosition.y - SCENE_BASE_FLOOR_Y) / MIST_HEIGHT_SCALE;
    const float heightChange = heightEye - heightPixel;
    const float layer = abs(heightChange) > MIST_INTEGRAL_HEIGHT_EPSILON
        ? (exp(-heightPixel) - exp(-heightEye)) / heightChange
        : exp(-heightPixel);
    float amount = MIST_DENSITY * distance * layer;
    // 床の近くの霧に、部屋全体に漂う薄い霧を足している（流れるむらは、下で一緒に掛けている）
    amount += MIST_AIR_DENSITY * distance;

    // 霧の濃淡：視線の先の床の近くを、ゆっくり流れる2層のノイズで、筋やかたまりにしている
    const float2 mistPoint = lerp(eye.xz, worldPosition.xz, MIST_SAMPLE_VIEW_FRACTION);
    const float2 flow = float2(CausticTime * MIST_FLOW_X, CausticTime * MIST_FLOW_Z);
    const float broad = FastValueNoise(mistPoint * MIST_BROAD_NOISE_SCALE + flow * MIST_BROAD_FLOW_SCALE);
    const float wisps = FastValueNoise(float2(mistPoint.x * MIST_WISP_NOISE_X - flow.x * MIST_WISP_FLOW_X, mistPoint.y * MIST_WISP_NOISE_Z + flow.y * MIST_WISP_FLOW_Z) + MIST_WISP_SEED);
    amount *= MIST_NOISE_BASE_DENSITY + broad * MIST_BROAD_NOISE_WEIGHT + wisps * MIST_WISP_NOISE_WEIGHT;
    // 2面の周回が進むほど、霧を濃くしている（LoopDepth。common.hlsl の b7）
    amount *= 1.0f + saturate(LoopDepth) * MIST_LOOP_DENSITY_GAIN;
    // デバッグ画面で調整する流れるもやの倍率（MistScale。common.hlsl の b7。1 で本編と同じ、0 で消す）
    amount *= MistScale;
    const float mist = saturate(1.0f - exp(-amount));

    // 霧の色：懐中電灯の外は闇に近い暗い灰緑。円錐の中は、懐中電灯の光を散らして白く浮かぶ（遠いほど光が届かない）
    float3 mistColor = MIST_UNLIT_TINT + Light.Ambient.rgb * MIST_AMBIENT_LIGHT_BLEND;
    // 電球や非常灯の光を受けた霧は、その光の色でかすむ（P.T. の廊下の電球のまわりの暖かいもや）
    mistColor += surroundingLight * MIST_SURROUNDING_LIGHT_BLEND;
    // 周回が深いほど、霧そのものも赤黒く濁らせている
    mistColor = lerp(mistColor, mistColor * MIST_DEEP_LOOP_TINT + MIST_DEEP_LOOP_RED_LIFT, saturate(LoopDepth));
    if (Light.Enable && Light.FlashlightEnabled)
    {
        const float3 pixelDirection = viewPosition / max(length(viewPosition), MIST_MIN_DIVISOR);
        const float beam = GetFlashlightBeamProfile(pixelDirection);
        const float reach = saturate(1.0f - distance / max(Light.Range, 1.0f));
        // 中心の光に加えて、翼の光（GetFlashlightSpillProfile）でも霧がうっすら光り、光の円のまわりがぼんやり明るくかすむ
        const float spill = GetFlashlightSpillProfile(pixelDirection);
        mistColor += Light.Diffuse.rgb * GetFlashlightTint(pixelDirection) * Light.Intensity * (beam + spill * MIST_FLASHLIGHT_SPILL_SCALE) * (MIST_FLASHLIGHT_BASE_SCATTER + reach * MIST_FLASHLIGHT_REACH_SCATTER);
    }
    return lerp(color, mistColor, mist);
}

// 天井の照明・非常灯・裸電球から下へ広がる光の筋（霧に散った光）。
// 視線が光の届く球を通る区間だけを、少ない点で調べて足し合わせている（光の届く範囲の外は計算しない）。
// 点光源の一覧は、その画素のタイルの一覧を使っている（タイルの一覧は、画面の奥の面より手前の光源をすべて含む）。
// 光の筋の調べる点の数と、霧が光を散らす濃さ
#define LIGHT_SHAFT_SAMPLES 5
// 半分の解像度から復元するときの、物の縁とみなす奥行きの差（距離に掛ける割合・足す量）と、その差で重みを下げる強さ、重みの合計の下限
#define LIGHT_SHAFT_UPSAMPLE_DEPTH_TOLERANCE 0.04f
#define LIGHT_SHAFT_UPSAMPLE_DEPTH_OFFSET 1.0f
#define LIGHT_SHAFT_UPSAMPLE_DEPTH_FALLOFF 0.5f
#define LIGHT_SHAFT_UPSAMPLE_MIN_WEIGHT 0.00001f
// 光の筋の方式（ScreenLightShaftsEnabled：-1 = 使わない、0 = この画素で積分、1 = 半分の解像度から復元）を分けるしきい値
#define LIGHT_SHAFT_MODE_THRESHOLD 0.5f
// インターリーブド・グラディエント・ノイズの係数（Jimenez 2014）
#define MIST_IGN_SCALE 52.9829189f
#define MIST_IGN_DIRECTION float2(0.06711056f, 0.00583715f)

Texture2D<float4> g_HalfLightShafts : register(SIGNAL_LOST_TEXTURE_REGISTER(SIGNAL_LOST_LIGHT_SHAFT_TEXTURE_SLOT));
// 光の筋の明るさ（倍率を掛ける前。下の GetLightShafts から呼ぶ）
float3 GetLightShaftsUnscaled(float3 worldPosition, uint lightListOffset, uint lightCount, float2 pixelPosition)
{
    const float3 eye = GetMistEyePosition();
    // 低設定では積分も復元も実行しない。0は別視点用の従来計算。
    if (ScreenLightShaftsEnabled < -LIGHT_SHAFT_MODE_THRESHOLD) return 0.0f;
    if (ScreenLightShaftsEnabled > LIGHT_SHAFT_MODE_THRESHOLD)
    {
        // 近い深度の4画素から復元する。壁の縁をまたぐ試料には小さい重みを与える。
        uint width, height; g_HalfLightShafts.GetDimensions(width, height);
        float2 p = (pixelPosition - LightViewportOffset - 0.5f) * LIGHT_SHAFT_RESOLUTION_SCALE;
        int2 base = int2(floor(p)); float2 f = frac(p);
        float distance = length(worldPosition-eye); float3 sum=0; float weights=0;
        [unroll] for(int y=0;y<2;++y) [unroll] for(int x=0;x<2;++x) {
            int2 cell=clamp(base+int2(x,y),int2(0,0),int2(width,height)-1);
            float4 shaftSample = g_HalfLightShafts.Load(int3(cell,0));
            // 奥行きの差による重みは、距離に比べて大きな差（物の縁をまたぐ所）だけで下げている。
            // 小さな差でも重みを変えると、斜めに見える壁で重みが画素ごとに揺れ、斜めの細かい格子模様になったため。
            const float depthGap = max(abs(shaftSample.w - distance) - distance * LIGHT_SHAFT_UPSAMPLE_DEPTH_TOLERANCE -
                LIGHT_SHAFT_UPSAMPLE_DEPTH_OFFSET, 0.0f);
            float weight=(x?f.x:1-f.x)*(y?f.y:1-f.y)/(1+depthGap*LIGHT_SHAFT_UPSAMPLE_DEPTH_FALLOFF);
            sum+=shaftSample.rgb*weight; weights+=weight;
        }
        return sum/max(weights,LIGHT_SHAFT_UPSAMPLE_MIN_WEIGHT);
    }
    const float3 toPixel = worldPosition - eye;
    const float rayLength = length(toPixel);
    const float3 rayDirection = toPixel / max(rayLength, LIGHT_SHAFT_MIN_DIVISOR);
    // 画素ごとに調べる位置を少しずらし、少ない点でも縞模様が出ないようにしている（インターリーブド・グラディエント・ノイズ）
    const float jitter = frac(MIST_IGN_SCALE * frac(dot(pixelPosition, MIST_IGN_DIRECTION)));
    const float2 flow = float2(CausticTime * LIGHT_SHAFT_FLOW_SPEED_X, CausticTime * LIGHT_SHAFT_FLOW_SPEED_Z);

    float3 scattered = 0.0f;
    [loop]
    for (uint i = 0; i < lightCount; ++i)
    {
        const ENVIRONMENT_POINT_LIGHT pointLight = GetPixelLight(lightListOffset, i);
        const float3 center = pointLight.PositionRange.xyz;
        const float range = max(pointLight.PositionRange.w, LIGHT_SHAFT_MIN_DIVISOR);
        [branch]
        if (center.y < LIGHT_SHAFT_MIN_HEIGHT)
        {
            continue;
        }
        const float2 segment = GetLightShaftSegment(eye, rayDirection, rayLength, center, range);
        const float segmentStart = segment.x;
        const float segmentEnd = segment.y;
        [branch]
        if (segmentEnd <= segmentStart)
        {
            continue;
        }

        const float stepLength = (segmentEnd - segmentStart) / LIGHT_SHAFT_SAMPLES;
        // 霧のむら：ゆっくり流れるノイズで、光の筋の中に濃い所と薄い所を作っている（区間の真ん中で1回だけ求めている）
        const float3 middlePoint = eye + rayDirection * ((segmentStart + segmentEnd) * 0.5f);
        const float haze = LIGHT_SHAFT_HAZE_BASE + FastValueNoise(middlePoint.xz * LIGHT_SHAFT_HAZE_SCALE + flow) * LIGHT_SHAFT_HAZE_RANGE;
        float lightScatter = 0.0f;
        [unroll]
        for (int sampleIndex = 0; sampleIndex < LIGHT_SHAFT_SAMPLES; ++sampleIndex)
        {
            const float3 samplePoint = eye + rayDirection *
                (segmentStart + (float(sampleIndex) + jitter) * stepLength);
            const float3 toLight = center - samplePoint;
            const float lightDistance = length(toLight);
            float attenuation = saturate(1.0f - lightDistance / range);
            attenuation *= attenuation;
            // 天井の器具から下へ広がる円錐の中だけを光らせている（真下ほど濃く、約60度より横では消える）
            const float cone = GetLightShaftConeWeight(toLight, lightDistance);
            // 光源のすぐそばは、照明そのものの明るさに任せて薄くしている
            const float awayFromFixture = smoothstep(LIGHT_SHAFT_FIXTURE_FADE_START, LIGHT_SHAFT_FIXTURE_FADE_END, lightDistance);
            lightScatter += attenuation * cone * awayFromFixture;
        }
        scattered += pointLight.ColorIntensity.rgb * pointLight.ColorIntensity.a * lightScatter * haze * stepLength;
    }
    // 光源の真下を長く見通したときに白く飛ばないよう、明るいほど伸びを抑えている（上限はおよそ0.35）
    const float3 shaft = scattered * LIGHT_SHAFT_DENSITY;
    return shaft / (1.0f + shaft * LIGHT_SHAFT_COMPRESSION);
}

// 天井の照明などから落ちる光の筋に、デバッグ画面で調整する倍率（LightShaftScale。common.hlsl の b7。1 で本編と同じ、0 で消す）を掛けている
float3 GetLightShafts(float3 worldPosition, uint lightListOffset, uint lightCount, float2 pixelPosition)
{
    return GetLightShaftsUnscaled(worldPosition, lightListOffset, lightCount, pixelPosition) * LightShaftScale;
}

#endif
