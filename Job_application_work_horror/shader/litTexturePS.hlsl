// ============================================================================
// シェーダーの役割: マテリアル・環境光・懐中電灯・天井灯・影・壁の古さ・霧を合わせて、3Dの面を照らしている（壁・天井・小物など、床以外のほとんどの面）。
// 定数バッファのスロットと入出力の形は、CPU側の定義と一致させている。
// ============================================================================

// テクスチャとサンプラー、使う部品、異変の手形、頂点シェーダーから受け取る値（LIT_PS_IN）、汚れ・水の跡・照明の値。
// 部品（litTextureStages.hlsli・wallSurface.hlsli）からも読むので、別のファイルにしている
#include "litTextureShared.hlsli"

#include "litTextureStages.hlsli"

// 画素の色を計算している：元の色 → 汚れと古さ → 環境光・天井灯・懐中電灯 → 濡れた光沢 → 自己発光 → 霧 → 色調
#if defined(PRINTED_SURFACE)
[earlydepthstencil]
#endif
float4 main(in LIT_PS_IN input) : SV_Target
{
    float4 color = input.col;

    // テクスチャがあればその色、なければマテリアルの色を使っている
    if (Material.TextureEnable)
    {
        color *= g_Texture.Sample(g_SamplerState, input.tex);
    }
    else
    {
        color *= Material.Diffuse;
    }
    // 2面の肖像画（portraitPS.hlsl）：元の色を、計算で描いた古い油絵の色に差し替えている。
    // マテリアルの色（肖像画の異変で赤黒く変わる）は、普段の色との比として掛けている。
    float paintingRelief = 0.0f;
    float3 paintingEmission = 0.0f;
#if defined(PORTRAIT_SURFACE)
    {
        // 目の状態は、肖像画の面ではマテリアルの Ambuent（使っていない値）で受け取っている（Wall::SetPortraitEyes）
        const PortraitPaint painting = GetPortraitPainting(saturate(input.tex), Material.Ambuent);
        const float3 portraitBaseDiffuse = PORTRAIT_BASE_DIFFUSE;
        color.rgb = painting.albedo * (Material.Diffuse.rgb / portraitBaseDiffuse);
        paintingRelief = painting.relief;
        paintingEmission = painting.emission;
    }
#endif
    // 2面の時計（clockPS.hlsl）：元の色を、計算で描いた文字盤の色に差し替えている。針の角度はマテリアルの Ambuent で受け取り
    // （Wall::SetClockHands）、マテリアルの色（3周目以降に赤黒く変わる）は、普段の色との比として掛けている。
#if defined(CLOCK_SURFACE)
    {
        const ClockPaint clockPaint = GetClockFace(saturate(input.tex), Material.Ambuent);
        const float3 clockBaseDiffuse = CLOCK_BASE_DIFFUSE;
        color.rgb = clockPaint.albedo * (Material.Diffuse.rgb / clockBaseDiffuse);
        paintingRelief = clockPaint.relief;
    }
#endif
    // 2面の偽の扉（doorPS.hlsl）：元の色を、計算で描いた木の扉の色に差し替えている。取っ手の側はマテリアルの Ambuent で受け取っている
#if defined(DOOR_SURFACE)
    {
        const DoorPaint doorPaint = GetDoorPainting(saturate(input.tex), Material.Ambuent);
        const float3 doorBaseDiffuse = DOOR_BASE_DIFFUSE;
        color.rgb = doorPaint.albedo * (Material.Diffuse.rgb / doorBaseDiffuse);
        paintingRelief = doorPaint.relief;
    }
#endif

    // 崩れて現れる・消える物（Wall::DissolveIn / DissolveOut）：ワールドの位置から作ったノイズが崩れ具合より小さい画素を捨て、
    // 残った所の縁を、焦げて燃えているように赤く光らせている（縁の明るさは下の「自ら光る色」の後で足している）。
    float dissolveEdge = 0.0f;
#if !defined(PRINTED_SURFACE)
    [branch]
    if (Material.Dissolve > 0.0f)
    {
        const float3 dissolvePosition = input.worldPos * DISSOLVE_NOISE_SCALE;
        const float dissolveNoise =
            FastValueNoise(dissolvePosition.xy + dissolvePosition.z * DISSOLVE_DEPTH_SKEW) * DISSOLVE_WEIGHT_A +
            FastValueNoise(dissolvePosition.zy * DISSOLVE_SCALE_B + DISSOLVE_SEED_B) * DISSOLVE_WEIGHT_B +
            FastValueNoise(dissolvePosition.xz * DISSOLVE_SCALE_C - DISSOLVE_SEED_C) * DISSOLVE_WEIGHT_C;
        // 崩れ具合0で何も捨てず、1ですべて捨てるよう、しきい値を少し広げている
        const float dissolveThreshold = Material.Dissolve * DISSOLVE_THRESHOLD_SCALE - DISSOLVE_THRESHOLD_OFFSET;
        clip(dissolveNoise - dissolveThreshold);
        dissolveEdge = 1.0f - smoothstep(0.0f, DISSOLVE_EDGE_WIDTH, dissolveNoise - dissolveThreshold);
    }
#endif

    // デバッグのフルブライト表示では、照明を使わずに返している
    if (IsFullbrightDebugView())
    {
        return GetFullbrightColor(color.rgb, input.viewNormal, input.viewPos);
    }

    // 計算で作る汚れは、不透明でテクスチャのない建材だけに使っている。
    // 光るパネルは汚さず、ブルームと天井の光の明るさを保っている。
    const float emissionEnergy = dot(
        abs(Material.Emission.rgb),
        AVERAGE_WEIGHTS);
    float3 detailWorldNormal = normalize(input.worldNormal);
    float grime = 0.0f;
    float wetness = 0.0f;
    // PBRの金属らしさと粗さ（金属の面は、下で錆と擦れ傷の分だけ場所ごとに変える）
    float pbrMetallic = Material.Metallic;
    float pbrRoughness = GetMaterialRoughness();
    float metalRustHeight = 0.0f;
#if !defined(PRINTED_SURFACE)
    if (!Material.TextureEnable && emissionEnergy < EMISSION_EPSILON)
    {
#if defined(ROCK_SURFACE)
        // 外の森の岩（rockPS.hlsl）：壁の汚れと古さの代わりに、岩の色むら・ひび・苔・地衣類・鉱物の粒・地面際の湿りを
        // 色・粗さ・濡れ具合・凹凸として付けている（rockSurface.hlsli）。粗さは配置ファイルの色の rough を元にしている
        const RockSurface rock = GetRockSurface(input.worldPos, input.worldNormal, color.rgb, pbrRoughness);
        // 雨で濡れた分（暗く・光沢・横の面を流れる水の筋）を足している（forestWetness.hlsli）
        const ForestWetSurface rockWet = ApplyForestRain(
            input.worldPos, input.worldNormal, rock.albedo, rock.wetness, rock.height, ROCK_RAIN_COLUMN_SCALE);
        color.rgb = rockWet.albedo;
        pbrRoughness = rock.roughness;
        wetness = rockWet.wetness;
        detailWorldNormal = ApplyHeightToNormal(
            input.worldPos, normalize(input.worldNormal), rock.height + rockWet.rivulet * RIVULET_HEIGHT, ROCK_BUMP_STRENGTH);
#elif defined(BARK_SURFACE)
        // 外の森の枯れ木・倒木・茂み（barkPS.hlsl）：木目に沿った縦の溝・横のひび・繊維・剥がれて出た地の木・苔・地衣類・根元の湿りを
        // 色・粗さ・濡れ具合・凹凸として付けている（barkSurface.hlsli）。木目の向きはマテリアルの環境の色で受け取っている（Wall::UploadMaterial）
        const BarkSurface bark = GetBarkSurface(
            input.worldPos, input.worldNormal, Material.Ambuent.xyz, color.rgb, pbrRoughness);
        // 雨で濡れた分を足している（樹皮は溝が細かいので、水の筋の列も細かくしている）
        const ForestWetSurface barkWet = ApplyForestRain(
            input.worldPos, input.worldNormal, bark.albedo, bark.wetness, bark.height, BARK_RAIN_COLUMN_SCALE);
        color.rgb = barkWet.albedo;
        pbrRoughness = bark.roughness;
        wetness = barkWet.wetness;
        detailWorldNormal = ApplyHeightToNormal(
            input.worldPos, normalize(input.worldNormal), bark.height + barkWet.rivulet * RIVULET_HEIGHT, BARK_BUMP_STRENGTH);
#elif defined(FACADE_SURFACE)
        // 外の森の研究所の外壁（facadePS.hlsl）：型枠の跡・Pコンの穴・雨だれ・白華・根元の泥と苔・ひびを、
        // 色・粗さ・濡れ具合・凹凸として付けている（facadeSurface.hlsli）。雨で濡れた分と、壁を流れる水の筋も重ねている
        const FacadeSurface facade = GetFacadeSurface(input.worldPos, input.worldNormal, color.rgb, pbrRoughness);
        const ForestWetSurface facadeWet = ApplyForestRain(
            input.worldPos, input.worldNormal, facade.albedo, facade.wetness, facade.height, FACADE_RAIN_COLUMN_SCALE);
        color.rgb = facadeWet.albedo;
        pbrRoughness = facade.roughness;
        wetness = facadeWet.wetness;
        detailWorldNormal = ApplyHeightToNormal(
            input.worldPos, normalize(input.worldNormal), facade.height + facadeWet.rivulet * FACADE_RIVULET_HEIGHT, FACADE_BUMP_STRENGTH);
#else
        grime = GetProceduralGrime(
            input.worldPos,
            input.worldNormal) * WallDampStrength;
        color.rgb *= 1.0f - grime * GRIME_DARKEN;
        color.rgb = lerp(
            color.rgb,
            color.rgb * GRIME_TINT,
            grime * GRIME_TINT_BLEND);

        // 壁の古さ（建物の壁と天井だけ）。0のときは前と同じ見た目になる。
        const float weathering = Material.WeatheringSurface ? WallWeathering : 0.0f;
#if defined(BREATHING_WALL_SURFACE)
        // 手形や継ぎ目は、膨らむ前の壁の面で場所を決める。光や影には変形後の位置と法線を使う。
        const WallAgeing ageing = GetWallAgeing(input.restPosition, input.restNormal, weathering);
#else
        const WallAgeing ageing = GetWallAgeing(
            input.worldPos, input.worldNormal, weathering);
#endif
        color.rgb *= ageing.tint;
        color.rgb *= 1.0f - ageing.cavity * AGEING_CAVITY_DARKEN;
        wetness = saturate(grime + ageing.damp * AGEING_DAMP_WETNESS);
        // 壁を伝う水の筋：湿った壁の所々を、細い水の筋が流れ落ちている（濡れて少し暗く、光沢が出る）
        const float trickle = weathering > 0.0f
            ? GetWallTrickle(input.worldPos, input.worldNormal, ageing.damp)
            : 0.0f;
        color.rgb *= 1.0f - trickle * TRICKLE_DARKEN;
        wetness = max(wetness, trickle);

        // 水が引いた柱の根元の湿り・濁流が這い上がった跡・血の手形の異変（litTextureStages.hlsli）
        ApplyWallWaterMarks(input, color, wetness);

        // 金属の錆と擦れ傷（金属らしさのある面だけ。pbrLighting.hlsli）。色・金属らしさ・粗さを場所ごとに変えている
        const MetalWear metalWear = GetMetalWear(
            color.rgb, pbrMetallic, pbrRoughness, input.worldPos, input.worldNormal);
        color.rgb = metalWear.baseColor;
        pbrMetallic = metalWear.metallic;
        pbrRoughness = metalWear.roughness;
        metalRustHeight = metalWear.height;

        // 汚れと古さの凹凸で、法線を傾けている（古さが濃いほど強く）。
        // 扉や家具などの小物は、コンクリートの壁より平らな面なので、凹凸を半分にしている
        // （懐中電灯で正面から照らすと、壁と同じ強さでは木の扉が叩いた金属のように見えるため）
        const float bumpStrength = Material.WeatheringSurface
            ? BUILDING_BUMP_STRENGTH * (1.0f + BUILDING_BUMP_WEATHERING * weathering)
            : PROP_BUMP_STRENGTH;
        // 画像の細かい凹凸（下の surfaceTextures.hlsli）を貼る種類と強さ。マテリアルの SurfaceKind で選び、自動なら
        // 金属の小物は鉄、建物の壁と天井はコンクリート、ほかは貼らない（木箱・机・扉は木、天井の照明の本体は塗装を指定している）
        const bool isMetalSurface = Material.Metallic > METAL_WEAR_MIN_METALLIC;
        const SurfaceDetailChoice surfaceChoice = ChooseSurfaceDetail(Material.SurfaceKind, isMetalSurface, Material.WeatheringSurface);
        const float surfaceDetailStrength = surfaceChoice.strength;
        // 計算の左官のざらつき（GetProceduralSurfaceHeight）は、鉄・木・塗装に付けると叩いた金属のようなでこぼこに見えるので、
        // コンクリート以外では画像を貼る強さの分だけ消している（錆の盛り上がりと古さの凹凸は残す）
        const float plasterHeightScale = surfaceChoice.layer != SURFACE_LAYER_CONCRETE ? 1.0f - saturate(surfaceDetailStrength) : 1.0f;
        detailWorldNormal = ApplyHeightToNormal(
            input.worldPos,
            normalize(input.worldNormal),
            GetProceduralSurfaceHeight(input.worldPos, input.worldNormal) * plasterHeightScale +
                ageing.height + paintingRelief + metalRustHeight * RUST_HEIGHT_SCALE,
            bumpStrength);

        // 画像の細かい凹凸（法線マップ）・くぼみ・粗さ・色の濃淡を、計算の凹凸の上に重ねている（surfaceTextures.hlsli）
        [branch]
        if (surfaceDetailStrength > 0.0f)
        {
#if defined(BREATHING_WALL_SURFACE)
            // 膨らむ壁は、膨らむ前の面に貼る（膨らんでも凹凸が壁の上を滑らない）
            const float3 surfacePosition = input.restPosition;
            const float3 surfaceGeometryNormal = input.restNormal;
#else
            const float3 surfacePosition = input.worldPos;
            const float3 surfaceGeometryNormal = input.worldNormal;
#endif
            // 鉄は錆びた所ほど凹凸を強くしている（GetMetalWear が金属らしさを下げた割合 = 錆の濃さ）
            const float rustAmount = isMetalSurface
                ? saturate(1.0f - pbrMetallic / max(Material.Metallic, METAL_WEAR_MIN_METALLIC))
                : 0.0f;
            const float normalStrength = surfaceDetailStrength * (surfaceChoice.layer == SURFACE_LAYER_METAL
                ? lerp(METAL_DETAIL_BARE_NORMAL, METAL_DETAIL_RUSTED_NORMAL, rustAmount)
                : surfaceChoice.normalScale);
            const SurfaceDetailSample surfaceDetail = SampleSurfaceDetail(
                surfacePosition, surfaceGeometryNormal, detailWorldNormal,
                surfaceChoice.layer, surfaceChoice.tileSize, normalStrength);
            detailWorldNormal = surfaceDetail.normal;
            const float surfaceBlend = saturate(surfaceDetailStrength);
            color.rgb *= lerp(1.0f, surfaceDetail.albedoScale, SURFACE_ALBEDO_BLEND * surfaceBlend);
            color.rgb *= lerp(1.0f, surfaceDetail.cavity, SURFACE_CAVITY_BLEND * surfaceBlend);
            pbrRoughness = saturate(pbrRoughness + surfaceDetail.roughnessDelta * SURFACE_ROUGHNESS_RANGE * surfaceBlend);
            pbrRoughness = AddSurfaceVarianceToRoughness(pbrRoughness, surfaceDetail.normalVariance);
        }
#endif
    }
#endif
    const float3 detailViewNormal = normalize(mul(
        float4(detailWorldNormal, 0.0f),
        View).xyz);

    // PBRの材質（金属・粗さの方式。pbrLighting.hlsli）。汚れと古さを付けた後の色を元の色にし、濡れた所は粗さを下げている。
    // 拡散反射（lighting）と鏡面反射（specularLighting）を光ごとに分けて足し、最後に材質の色と合わせている。
    const PbrSurface surface = MakePbrSurface(
        color.rgb, pbrMetallic, pbrRoughness, wetness);
    const float3 viewDirection = normalize(-input.viewPos);
    float3 specularLighting = 0.0f;

    // 上下で色を変えた環境光と、DDGI の間接光（壁や床で跳ね返った光）から始めている
    float3 lighting = GetHemisphereAmbient(detailWorldNormal) + GetScreenIndirectLight(input.pos.xy);
    const float distanceFromCamera = length(input.viewPos);

    // 天井の点光源は、パネルだけでなく、近くの床と壁も照らしている。
    uint pointLightListOffset;
    const uint pointLightCount =
        GetPixelLightCount(input.pos.xy, pointLightListOffset);
    AddPointLights(input, pointLightListOffset, pointLightCount, detailWorldNormal, detailViewNormal, viewDirection, surface,
        lighting, specularLighting);

    // 部屋の角の暗がり。環境光と天井灯には全部、懐中電灯には一部だけ掛けている（照らせば角も見えるように）。
    // 画面空間の環境遮蔽（SSAO）も重ね、小物の下や物と物の隙間まで暗くしている（懐中電灯には一部だけ）
    const float screenOcclusion = GetScreenAmbientOcclusion(input.pos.xy);
#if defined(PRINTED_SURFACE)
    // 貼り付けた壁までの距離は配置時に分かるので、画素ごとに壁の一覧を走査しない。
    const float roomOcclusion = screenOcclusion * (OcclusionBoxCount > 0
        ? ComputeRoomOcclusion(input.worldPos, detailWorldNormal, Material.Ambuent.x) : 1.0f);
#elif defined(BREATHING_WALL_SURFACE)
    // 膨らんだ所は自分の壁の箱から離れるので、そのままでは「すぐ近くの別の壁（角）」と取り違えて強く暗くなる
    // （膨らみの形に沿った、格子状のギザギザの暗がりになっていた）。部屋の角の暗がりは、膨らむ前の面で求める
    const float roomOcclusion = GetRoomOcclusion(input.restPosition, input.restNormal) * screenOcclusion;
#else
    const float roomOcclusion = GetRoomOcclusion(input.worldPos, normalize(input.worldNormal)) * screenOcclusion;
#endif
    lighting *= roomOcclusion;
    specularLighting *= roomOcclusion;
    const float flashlightOcclusion = lerp(1.0f, roomOcclusion, FLASHLIGHT_ROOM_OCCLUSION);

#if !defined(PRINTED_SURFACE)
    // 環境の映り込み（IBL）：視線を面で反射した向きの景色を、環境マップから粗さに応じたぼやけ具合で読み、
    // 粗さと見る角度に応じた割合で足している。金属は拡散反射を持たないので、この映り込みで金属に見える
    // （非常灯や照明の光だまりが、配管や額縁に赤く・白く映る）。環境マップのない所でも、環境光だけは映している。
    {
        const float nDotV = saturate(dot(detailViewNormal, viewDirection));
        const float3 reflectedView = reflect(-viewDirection, detailViewNormal);
        // ビュー空間の向きをワールドへ戻している（回転の逆 = 転置）
        const float3 reflectedWorld = mul((float3x3)View, reflectedView);
        const float3 environment = max(
            GetHemisphereAmbient(reflectedWorld),
            SampleEnvironment(reflectedWorld, surface.roughness));
        specularLighting += environment
            * EnvironmentBrdfApprox(surface.f0, surface.roughness, nDotV)
            * GetSpecularOcclusion(nDotV, roomOcclusion, surface.roughness);
    }

#endif
    // 懐中電灯の光：円錐の形・距離による弱まり・レンズの模様・面の向き・影を掛け合わせている
    AddFlashlight(input, distanceFromCamera, detailViewNormal, viewDirection, surface, flashlightOcclusion,
        lighting, specularLighting);

    // 懐中電灯の翼の光：明るい中心の外にも広がる、ぼんやりした弱い光（flashlightLighting.hlsli）
    lighting += GetFlashlightSpillLight(input.viewPos, detailViewNormal) * flashlightOcclusion;

#if !defined(PRINTED_SURFACE)
    // 浸水した床（西棟）や、波の立った水たまりの水面で跳ね返った懐中電灯の光が、壁や天井にゆらゆら映る（waterCaustics.hlsli）
    lighting += Light.Diffuse.rgb * GetWaterCausticLight(input.worldPos, normalize(input.worldNormal));

    // 拡散反射（金属ほど弱い）と鏡面反射を合わせている。湿った壁の冷たい光沢も、濡れて粗さが下がった鏡面反射として出ている。
    // 技術デモでPBRを止めているときは、これまでの拡散反射だけの描き方にしている（金属も色のまま、鏡面反射なし）
    color.rgb = PointShadowOptions.y > PBR_DISABLED_THRESHOLD
        ? color.rgb * lighting
        : surface.diffuseColor * lighting + specularLighting;
#else
    // つや消しの印刷物は、受けた光を紙面の色に掛ける。
    color.rgb *= lighting;
#endif

    // 自ら光る色を足している。0〜1の画面に出したい明るさで決めてあるので、トーンマッピングの後にその明るさで見えるHDRの値に直している（toneMapping.hlsli）
    color.rgb += InverseToneMapEmission(Material.Emission.rgb + paintingEmission);
    // 崩れている縁：焦げて黒ずみ、その外側が燃えるように赤く光る
    color.rgb *= 1.0f - dissolveEdge * DISSOLVE_CHAR_DARKEN;
    color.rgb += DISSOLVE_GLOW_COLOR * (dissolveEdge * dissolveEdge) * DISSOLVE_GLOW_STRENGTH;

    // 高さの違う霧を重ね、近くの見やすさを保ちながら、遠くの輪郭を分けている。
    // 部屋全体を一様に白くせず、床の近くに霧を集めている。
    // 2面の周回が進むほど、霧が近くから濃くなる（LoopDepth。horrorGrade.hlsli）
    const float distanceFog = GetHorrorDistanceFog(distanceFromCamera, LoopDepth);
    const float heightFromFloor = max(input.worldPos.y - SCENE_BASE_FLOOR_Y, 0.0f);
    const float heightDensity = exp(-heightFromFloor * HEIGHT_FOG_DECAY);
    const float nearSuppression =
        smoothstep(HEIGHT_FOG_NEAR_START, HEIGHT_FOG_NEAR_END, distanceFromCamera);
    const float fogVariation = HEIGHT_FOG_BASE_VARIATION +
        FastValueNoise(input.worldPos.xz * HEIGHT_FOG_NOISE_SCALE + HEIGHT_FOG_NOISE_OFFSET) * HEIGHT_FOG_NOISE_WEIGHT;
    const float heightFog =
        heightDensity * nearSuppression * fogVariation * HEIGHT_FOG_STRENGTH * GetHorrorHeightFogScale(LoopDepth);
    const float fogFactor = saturate(distanceFog + heightFog);
    // 遠くは灰色のもやではなく、闇に溶けていく
    const float3 fogColor = GetHorrorFogColor(Light.Ambient.rgb, LoopDepth);
    color.rgb = lerp(color.rgb, fogColor, fogFactor);
    // 床の近くに溜まって流れる霧（懐中電灯の円錐の中だけ白く浮かぶ。horrorMist.hlsli）
    color.rgb = ApplyHorrorMist(color.rgb, input.worldPos, input.viewPos, lighting);
    // 天井の照明や非常灯から下へ落ちる光の筋（霧に散った光。horrorMist.hlsli）
    color.rgb += GetLightShafts(input.worldPos, pointLightListOffset, pointLightCount, input.pos.xy);
    color.rgb = ApplyFilmicHorrorGrade(color.rgb, LoopDepth);

    // デバッグ表示：1=法線、2=懐中電灯の影、3=照明だけ、6=壁の湿り気、7=タイルごとの光源の数。4・5は床（水たまり・反射）用の表示なので、壁は黒にしている
    if (DebugViewMode == DEBUG_VIEW_NORMAL)
    {
        return float4(detailWorldNormal * 0.5f + 0.5f, 1.0f);
    }
    if (DebugViewMode == DEBUG_VIEW_FLASHLIGHT_SHADOW)
    {
        const float shadowVisibility =
            GetFlashlightShadow(input.shadowPos);
        return float4(shadowVisibility.xxx, 1.0f);
    }
    if (DebugViewMode == DEBUG_VIEW_LIGHTING)
    {
        return float4(saturate(lighting * DEBUG_VIEW_LIGHTING_SCALE), 1.0f);
    }
    if (DebugViewMode == DEBUG_VIEW_WALL_DAMP)
    {
        return float4(saturate(grime).xxx, 1.0f);
    }
    if (DebugViewMode == DEBUG_VIEW_LIGHT_TILES)
    {
        return GetLightTileHeatmap(input.pos.xy, pointLightCount);
    }
    // 9 = PBRの材質（赤 = 金属らしさ、緑 = 粗さ、青 = 濡れ具合）
    if (DebugViewMode == DEBUG_VIEW_AMBIENT_OCCLUSION)
    {
        return float4(screenOcclusion.xxx, 1.0f);
    }
    if (DebugViewMode == DEBUG_VIEW_PBR_MATERIAL)
    {
        return float4(surface.metallic, surface.roughness, saturate(wetness), 1.0f);
    }
    if (DebugViewMode >= DEBUG_VIEW_PUDDLE)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }

    // 音で輪郭が浮かぶ部屋：広がる音の輪が通る所と、通り過ぎた後の輪郭を光らせている（輪がないときは何も足さない）
    color.rgb += GetEchoReveal(input.worldPos, normalize(input.worldNormal));
    return color;
}

