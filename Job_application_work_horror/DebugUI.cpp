// ============================================================================
// ファイルの役割: ImGuiによるデバッグ画面と、ライティング・演出の値をゲーム中に調整する機能を提供している。
// 主な技術: Dear ImGui、ゲーム中のパラメータ編集、デバッグ用の表示切り替え
// ============================================================================

#include "DebugUI.h"
#include <array>
#include "Stage2SceneConstants.h"
#include "GIUpdateSettings.h"

#include "Game.h"
#include "TiledLighting.h"
#include "GpuTimer.h"
#include "Ground.h"
#include "ForestGrass.h"
#include "ModelCache.h"
#include "PostProcess.h"
#include "Renderer.h"
#include "Scene.h"
#include "TechDemo.h"

#include <algorithm>
#include <filesystem>

// ENABLE_IMGUIはDebugとReleaseの両方で定義している（配布する exe でも F1 で技術の比較・性能の表示を開けるように）。
// 定義を外してビルドすると、下の関数はほとんど何もしない。配置エディタだけは ENABLE_LAYOUT_EDITOR（Debugだけ）で分けている
#if defined(ENABLE_IMGUI)
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam);
#endif

namespace
{
    // カリングの結果（本描画・影・反射それぞれで描いた数と省いた数）。ImGuiを外したビルドでも受け取るだけ受け取っている
    unsigned int g_MainDrawn = 0;
    unsigned int g_MainCulled = 0;
    unsigned int g_ShadowDrawn = 0;
    unsigned int g_ShadowCulled = 0;
    unsigned int g_ReflectionDrawn = 0;
    // 反射のレイトレーシングの BVH：三角形の数・ノードの数・最後に作るのにかかった時間・作り直した回数・2段目の動いている物の数
    unsigned int g_RtTriangles = 0;
    unsigned int g_RtNodes = 0;
    float g_RtBuildMilliseconds = 0.0f;
    unsigned int g_RtBuildCount = 0;
    unsigned int g_RtDynamicInstances = 0;
#if defined(ENABLE_IMGUI)
    // 初期化済みか、画面を開いているか、調整中にゲームを止めるか
    bool g_Initialized = false;
    bool g_Visible = false;
    bool g_PauseGameplay = false;
    // 画面効果の値をデバッグ画面の値で上書きするか、と上書きする値
    bool g_OverridePostProcess = false;
    bool g_EnableBloom = true;
    bool g_EnableNoise = true;
    bool g_EnableVolumetricLight = false;
    // 始めの値は、画面効果の普段の値（レンズの歪みは作った直後の値、レンズの汚れは調整しやすいよう少し強め）
    constexpr float InitialLensDirtStrength = 0.16f;
    float g_VolumetricIntensity = Effect::PostProcess::DefaultVolumetricIntensity;
    float g_BloomIntensity = Effect::PostProcess::DefaultBloomIntensity;
    float g_NoiseAmount = Effect::PostProcess::DefaultNoiseAmount;
    float g_VignetteStrength = Effect::PostProcess::DefaultVignetteStrength;
    float g_Exposure = Effect::PostProcess::DefaultExposure;
    float g_LensDistortion = Effect::PostProcess::StartupLensDistortionStrength;
    float g_CorridorTension = 0.0f;
    float g_FilmGradeStrength = Effect::PostProcess::DefaultFilmGradeStrength;
    float g_LensDirtStrength = InitialLensDirtStrength;
    float g_SignalInterference = 0.0f;
    // 壁の湿り気の強さ（シェーダーへ渡している）
    float g_WallDampStrength = 1.0f;
    // タイルベースライティングで、タイルの一番奥の深度より奥の光源を外すか（外す前との比較用）
    bool g_TileDepthBounds = true;
    // DDGI の間接光を使うか（使わない場合との比較用）
    bool g_GlobalIllumination = true;
    int g_GIUpdateFrames = Effect::GIUpdateSettings::DefaultFrames;
    // 画面の明るさから目の慣れの倍率を求める自動露出を使うか（使わない場合との比較用）
    bool g_AutoExposure = true;
    // トーンマッピングの曲線（0 = ACES、1 = HDRにする前に近い曲線。Effect::ToneMapMode の番号）
    int g_ToneMapMode = static_cast<int>(Effect::ToneMapMode::Aces);
    // 「技術の比較」で選ぶ値：DDGI の間接光の強さ、懐中電灯の影の方式、水たまりの反射の方式（どれも初めは本編と同じ）
    float g_GIIntensity = 1.0f;
    int g_ShadowModeChoice = static_cast<int>(Tools::TechDemo::DefaultShadowMode);
    int g_ReflectionChoice = static_cast<int>(Tools::TechDemo::DefaultReflectionMethod);
    // レイ反射の光線を、BVH の本物の三角形に当てるか（外すと、部屋の形と小物の箱に当てる前の方式）
    bool g_RayTracingChoice = true;
    // レイトレーシングを丸ごと使うか（外すと、BVH も床・水たまりのレイ反射も止め、床の反射を「なし」にする）
    bool g_RayTracingMaster = true;
    // 霧（反射の映り込みを霧なしで見比べるため）：使うか、距離の霧・床の近くの霧・流れるもや・光の筋の倍率（1 で本編と同じ）
    bool g_FogEnabled = true;
    float g_DistanceFogScale = 1.0f;
    float g_HeightFogScale = 1.0f;
    float g_MistScale = 1.0f;
    float g_LightShaftScale = 1.0f;
    // 霧の倍率のスライダーの上限（本編の3倍まで濃くできる）
    constexpr float MaxFogScaleSlider = 3.0f;
    // 壁・鉄・木・塗装に貼る画像の細かい凹凸（法線マップ）：貼るか、材質ごとの強さ（1 で本編と同じ）
    bool g_SurfaceDetailEnabled = true;
    float g_ConcreteDetailStrength = 1.0f;
    float g_MetalDetailStrength = 1.0f;
    float g_WoodDetailStrength = 1.0f;
    float g_PaintDetailStrength = 1.0f;
    // 凹凸の強さのスライダーの上限
    constexpr float MaxSurfaceDetailSlider = 3.0f;
    // DDGI の強さのスライダーの上限（強めにして、間接光がどこに効いているかを見せる）
    constexpr float MaxGIIntensitySlider = 3.0f;
    // トーンマッピングの曲線のグラフ：大きさ、横軸（HDRの明るさ）の一番右、線を引く点の数と太さ
    constexpr float ToneCurveWidth = 380.0f;
    constexpr float ToneCurveHeight = 150.0f;
    constexpr float ToneCurveMaxInput = 6.0f;
    constexpr int ToneCurveSamples = 64;
    constexpr float ToneCurveThickness = 2.0f;
    constexpr float ToneCurveSelectedThickness = 3.5f;
    // 日本語のフォントの大きさ（Windows に入っているフォントを読む。見つからなければ ImGui の標準のフォント）
    constexpr float JapaneseFontSize = 17.0f;
    // 直近のフレーム時間（グラフ表示用。この数だけ覚えている）と、次に書く位置
    constexpr int FrameHistoryCount = 120;
    float g_FrameTimes[FrameHistoryCount]{};
    int g_FrameTimeOffset = 0;
    // シェーダーのデバッグ表示の番号（0は通常の画面）
    int g_DebugViewMode = ShaderDebugView::Final;
    // 窓と枠の角の丸み
    constexpr float WindowRounding = 3.0f;
    constexpr float FrameRounding = 2.0f;
    // 危険度を百分率で見せる倍率
    constexpr float PercentScale = 100.0f;
    // スライダーの上限（見た目が壊れない調整の幅）：ブルーム、ノイズ、周辺減光、壁の湿り気
    constexpr float MaxBloomSlider = 2.0f;
    constexpr float MaxNoiseSlider = 0.50f;
    constexpr float MaxVignetteSlider = 1.20f;
    constexpr float MaxWallDampSlider = 2.0f;
#endif
}

// ImGuiを作り、Win32とDirect3D 11の描画の仕組みにつないでいる
bool Debug::UI::Init(HWND window)
{
#if defined(ENABLE_IMGUI)
    if (g_Initialized)
    {
        return true;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // キーボードで項目を選べるようにし、窓の配置は imgui_debug_layout.ini に保存している
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "imgui_debug_layout.ini";

    // 日本語の説明を出すため、Windows に入っている日本語のフォントを読んでいる（漢字は常用漢字の範囲）。
    // 見つからない PC では ImGui の標準のフォント（英数字だけ）のまま
    for (const char* fontPath : { "C:\\Windows\\Fonts\\meiryo.ttc", "C:\\Windows\\Fonts\\YuGothM.ttc", "C:\\Windows\\Fonts\\msgothic.ttc" })
    {
        std::error_code error;
        if (std::filesystem::exists(fontPath, error) &&
            io.Fonts->AddFontFromFileTTF(fontPath, JapaneseFontSize, nullptr, io.Fonts->GetGlyphRangesJapanese()) != nullptr)
        {
            break;
        }
    }

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = WindowRounding;
    style.FrameRounding = FrameRounding;

    if (!ImGui_ImplWin32_Init(window))
    {
        ImGui::DestroyContext();
        return false;
    }

    if (!ImGui_ImplDX11_Init(
        Renderer::GetDevice(),
        Renderer::GetDeviceContext()))
    {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    g_Initialized = true;
#else
    (void)window;
#endif
    return true;
}

// ImGuiを終了している
void Debug::UI::Uninit()
{
#if defined(ENABLE_IMGUI)
    if (!g_Initialized)
    {
        return;
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    g_Initialized = false;
    g_Visible = false;
#endif
}

// F1が押されていたら画面の表示を切り替え、ImGuiの新しいフレームを始めている
void Debug::UI::BeginFrame()
{
#if defined(ENABLE_IMGUI)
    if (!g_Initialized)
    {
        return;
    }

    if ((GetAsyncKeyState(VK_F1) & 1) != 0)
    {
        g_Visible = !g_Visible;
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    // デバッグ画面を開いている間だけ、ImGuiがマウスカーソルを描いている
    ImGui::GetIO().MouseDrawCursor = g_Visible;
#endif
}

// デバッグ画面で決めた値を反映している。シェーダーのデバッグ表示はいつも反映し、
// 画面効果の値は「Override post process」をオンにしたときだけ上書きしている
void Debug::UI::ApplyTuning(Effect::PostProcess& postProcess)
{
#if defined(ENABLE_IMGUI)
    Renderer::SetDebugViewMode(
        g_DebugViewMode, g_WallDampStrength);
    postProcess.SetAutoExposureEnabled(g_AutoExposure);
    postProcess.SetToneMapMode(static_cast<Effect::ToneMapMode>(g_ToneMapMode));
    // 「技術の比較」で選んだ影と反射の方式
    Tools::TechDemo::SetShadowModeOverride(g_ShadowModeChoice);
    // レイトレを「完全に消す」にしたときは、選んである反射の方式より優先して、BVH も床の反射も止める
    Tools::TechDemo::SetReflectionMethodOverride(g_RayTracingMaster
        ? g_ReflectionChoice : static_cast<int>(Tools::TechDemo::ReflectionMethod::Off));
    Tools::TechDemo::SetRayTracingOverride(g_RayTracingMaster && g_RayTracingChoice ? 1 : 0);
    // 霧の倍率（「霧を使う」を外すと全部0）
    const float fogOn = g_FogEnabled ? 1.0f : 0.0f;
    Renderer::SetFogTuning(g_DistanceFogScale * fogOn, g_HeightFogScale * fogOn, g_MistScale * fogOn, g_LightShaftScale * fogOn);
    // 細かい凹凸の強さ（「貼る」を外すと全部0）
    const float surfaceDetailOn = g_SurfaceDetailEnabled ? 1.0f : 0.0f;
    Renderer::SetSurfaceDetailTuning(g_ConcreteDetailStrength * surfaceDetailOn, g_MetalDetailStrength * surfaceDetailOn,
        g_WoodDetailStrength * surfaceDetailOn, g_PaintDetailStrength * surfaceDetailOn);

    if (!g_OverridePostProcess)
    {
        return;
    }

    postProcess.SetNoise(g_EnableNoise);
    postProcess.SetVolumetricLight(g_EnableVolumetricLight);
    postProcess.SetVolumetricIntensity(g_VolumetricIntensity);
    postProcess.SetBloomEnabled(g_EnableBloom);
    postProcess.SetBloomIntensity(g_BloomIntensity);
    postProcess.SetAtmosphere(g_NoiseAmount, g_VignetteStrength);
    postProcess.SetExposure(g_Exposure);
    postProcess.SetLensDistortionStrength(g_LensDistortion);
    postProcess.SetCorridorTension(g_CorridorTension);
    postProcess.SetFilmGradeStrength(g_FilmGradeStrength);
    postProcess.SetLensDirtStrength(g_LensDirtStrength);
    postProcess.SetSignalInterference(g_SignalInterference);
#else
    (void)postProcess;
#endif
}

#if defined(ENABLE_IMGUI)
// デバッグ画面の区切りごとの中身（Debug::UI::Draw から順に呼んでいる）
namespace
{
    // 画面の最初の幅、プリセットのボタンの幅
    constexpr float PanelWidth = 430.0f;
    constexpr float PresetButtonWidth = 196.0f;
    // FPS の色分け：これ以上なら緑、次の値以上なら黄、それ未満は赤
    constexpr float GoodFps = 57.0f;
    constexpr float AcceptableFps = 45.0f;
    const ImVec4 GoodFpsColor(0.38f, 0.90f, 0.48f, 1.0f);
    const ImVec4 AcceptableFpsColor(0.95f, 0.76f, 0.25f, 1.0f);
    const ImVec4 SlowFpsColor(0.95f, 0.30f, 0.28f, 1.0f);
    // フレーム時間のグラフ：縦軸の一番上（30fps の1フレーム）と、グラフの高さ
    constexpr float MillisecondsPerSecond = 1000.0f;
    constexpr float FrameGraphMaxMilliseconds = 33.33f;
    constexpr float FrameGraphHeight = 72.0f;
    // 森の草の LOD を色で見せるデバッグ表示の番号（common.hlsl の番号と同じ）
    constexpr int GrassLodDebugView = ShaderDebugView::GrassLod;
    // 画面効果の演出を試しに再生する強さと長さ
    constexpr float TestBloomPeak = 1.65f;
    constexpr float TestBloomSeconds = 0.65f;
    constexpr float TestHorrorStrength = 0.85f;
    constexpr float TestHorrorSeconds = 0.75f;
    constexpr float TestLensMoistureStrength = 0.75f;
    constexpr float TestLensMoistureSeconds = 2.5f;

    // FPSとフレーム時間（60fps近くは緑、45fps以上は黄、それ未満は赤）、フレーム時間のグラフ、描画の段階ごとのGPU時間
    void DrawPerformanceSection(Core::Game* game)
    {
        const float currentFps = ImGui::GetIO().Framerate;
        const float currentFrameMs = MillisecondsPerSecond * ImGui::GetIO().DeltaTime;
        g_FrameTimes[g_FrameTimeOffset] = currentFrameMs;
        g_FrameTimeOffset = (g_FrameTimeOffset + 1) % FrameHistoryCount;
        const ImVec4 performanceColor = currentFps >= GoodFps
            ? GoodFpsColor
            : (currentFps >= AcceptableFps ? AcceptableFpsColor : SlowFpsColor);
        ImGui::TextColored(performanceColor, "FPS %.1f  Frame %.2f ms",
            currentFps,
            MillisecondsPerSecond / (ImGui::GetIO().Framerate > 0.0f
                ? ImGui::GetIO().Framerate
                : 1.0f));
        ImGui::PlotLines("##FrameTimes", g_FrameTimes, FrameHistoryCount,
            g_FrameTimeOffset, "Frame time (16.67 ms = 60 FPS)",
            0.0f, FrameGraphMaxMilliseconds, ImVec2(-1.0f, FrameGraphHeight));
        // 描画の段階ごとのGPU時間（タイムスタンプのクエリで測っている）
        if (!ImGui::CollapsingHeader("GPU Performance", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }
        ImGui::Text("CPU frame       %.2f ms", currentFrameMs);
        // 測れた時間・省いた・測れない・待っている、のどれかを表示する関数
        const auto drawGpuTiming = [](const char* label, GpuTiming timing)
        {
            switch (timing.Status)
            {
            case GpuTimingStatus::Available:
                ImGui::Text("%-15s %.3f ms", label, timing.Milliseconds);
                break;
            case GpuTimingStatus::Skipped:
                ImGui::Text("%-15s Skipped", label);
                break;
            case GpuTimingStatus::Invalid:
                ImGui::Text("%-15s N/A", label);
                break;
            default:
                ImGui::Text("%-15s Waiting", label);
                break;
            }
        };

        GpuTimer* gpuTimer = game == nullptr ? nullptr : game->GetGpuTimer();
        if (gpuTimer == nullptr)
        {
            return;
        }
        drawGpuTiming("GPU total", gpuTimer->GetTiming(GpuPass::Total));
        drawGpuTiming("Shadow", gpuTimer->GetTiming(GpuPass::Shadow));
        drawGpuTiming("Reflection", gpuTimer->GetTiming(GpuPass::Reflection));
        drawGpuTiming("Main scene", gpuTimer->GetTiming(GpuPass::MainScene));
        drawGpuTiming("Bloom", gpuTimer->GetTiming(GpuPass::Bloom));
        drawGpuTiming("PostProcess", gpuTimer->GetTiming(GpuPass::PostProcess));
        drawGpuTiming("Water ripples", gpuTimer->GetTiming(GpuPass::WaterRipples));
        drawGpuTiming("Environment probe", gpuTimer->GetTiming(GpuPass::EnvironmentProbe));
        drawGpuTiming("Bulb shadow", gpuTimer->GetTiming(GpuPass::BulbShadow));
        drawGpuTiming("Ambient occlusion", gpuTimer->GetTiming(GpuPass::AmbientOcclusion));
        drawGpuTiming("DDGI indirect light", gpuTimer->GetTiming(GpuPass::GlobalIllumination));
        ImGui::TextDisabled("4-frame query ring / no GPU wait");
    }

    // カリングの結果・光源とタイルの数・DDGIの切り替え・音の数・モデルの使い回し・森の草の本数と、外の森を開くボタン
    void DrawSceneStats(Core::Game* game)
    {
        ImGui::Text("Main objects: %u drawn / %u culled",
            g_MainDrawn, g_MainCulled);
        ImGui::Text("Shadow casters: %u drawn / %u culled",
            g_ShadowDrawn, g_ShadowCulled);
        if (game != nullptr)
        {
            // タイルベースライティング: 光源の数と、Compute Shaderで判定したタイルの数を表示している。
            const Effect::TiledLighting* tiledLighting = game->GetTiledLighting();
            ImGui::Text("Point lights: %u / %u   Light tiles: %u (16x16)",
                tiledLighting->GetLightCount(),
                Effect::TiledLighting::MaxLights,
                tiledLighting->GetTileCount());
            // 深度プリパスの深度で、タイルの一番奥より奥の光源を外すか（Light tilesの表示で効果を比べられる）
            ImGui::Checkbox("Tile depth bounds (cull lights behind walls)", &g_TileDepthBounds);
            ImGui::Checkbox("DDGI indirect light (probes)", &g_GlobalIllumination);
            if (g_GlobalIllumination)
            {
                ImGui::SliderInt("GI update over N frames", &g_GIUpdateFrames,
                    Effect::GIUpdateSettings::MinFrames, Effect::GIUpdateSettings::MaxFrames);
            }
            ImGui::Text("Spatial voices: %zu / %zu (X3DAudio)",
                game->GetActiveSpatialVoiceCount(),
                Sound::MaxSpatialVoices);
        }
        // モデルの読み込みを使い回せた回数（同じモデルを2回読まないようにしている効果の確認用）
        const ModelCacheStats modelCacheStats = ModelCache::GetStats();
        ImGui::Text("Model cache: %zu loaded / %llu hit / %llu miss",
            modelCacheStats.LoadedModels,
            static_cast<unsigned long long>(modelCacheStats.CacheHits),
            static_cast<unsigned long long>(modelCacheStats.CacheMisses));
        ImGui::Text("Assimp loads through cache: %llu",
            static_cast<unsigned long long>(modelCacheStats.AssimpLoads));
        // 水面の反射のキューブマップ（技術デモで選んだときだけ）に描いた物の数
        ImGui::Text("Reflection probe objects: %u drawn", g_ReflectionDrawn);
        ImGui::Separator();

        if (game == nullptr)
        {
            return;
        }
        // 外の森を開く（タイトルで選ぶか、--forest で起動しても開ける）
        if (ImGui::Button("外の森を開く"))
        {
            game->RequestSceneChange(SceneName::Forest);
        }
        // LODと区画のカリングで、本数がどれだけ減ったかを確認する。
        if (const ForestGrass* grass = game->GetObj<ForestGrass>("ForestGrass"))
        {
            ImGui::Text("森の草: %u 本 / 描画 %u 本 / %u 区画",
                grass->GetBladeCount(), grass->GetDrawnBladeCount(), grass->GetDrawnChunkCount());
        }
    }

    // 2面の進行の確認と、イベントをすぐ再生するボタン（2面の間だけ表示している）。
    // ボタンの操作はすぐ実行せず、次のゲームの更新の始めに実行している（描画中に状態を変えないため）
    void DrawStage2EventSection(Core::Game* game)
    {
        Scene* scene = game == nullptr ? nullptr : game->GetScene();
        SceneDebugInfo sceneDebugInfo{};
        if (scene == nullptr || !scene->TryGetDebugInfo(sceneDebugInfo) ||
            !ImGui::CollapsingHeader("2面 イベント確認", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }
        ImGui::Text("ループ %d / 3", sceneDebugInfo.progressionStep);
        ImGui::Text("探す異変  1周目: %s  2周目: %s",
            sceneDebugInfo.firstAnomaly, sceneDebugInfo.secondAnomaly);
        ImGui::Text("信号 %d / 3  足音危険度 %.0f%%",
            sceneDebugInfo.puzzleStep, sceneDebugInfo.threatLevel * PercentScale);
        ImGui::Text("失敗回数 %d  再試行補助 %s",
            sceneDebugInfo.puzzleMistakeCount,
            sceneDebugInfo.puzzleMistakeCount >= Stage2SignalStalkerMaxAssist ? "強" :
                (sceneDebugInfo.puzzleMistakeCount == 1 ? "弱" : "なし"));
        ImGui::Text("最終イベント: %s  出口: %s",
            sceneDebugInfo.finalSequenceArmed ? "準備済み" : "待機中",
            sceneDebugInfo.exitReady ? "解錠" : "施錠");

        // ボタンの文字と、押したときに頼む操作。sameLine が true のボタンは、前のボタンと同じ行に並べる
        struct ActionButton
        {
            const char* Label;
            SceneDebugAction Action;
            bool SameLine;
        };
        const ActionButton buttons[] =
        {
            { "ループを1回進める", SceneDebugAction::AdvanceProgression, false },
            { "最終停電を再生", SceneDebugAction::PlayFinalSequence, true },
            { "視線ライト演出を再生", SceneDebugAction::PlayLightingEvent, false },
            { "鏡の異変を出す", SceneDebugAction::ShowMirrorAnomaly, true },
            { "肖像画の異変を出す", SceneDebugAction::ShowPortraitAnomaly, true },
            { "偽の扉の異変を出す", SceneDebugAction::ShowFalseDoorAnomaly, true },
            { "見えない影の異変を出す", SceneDebugAction::ShowUnseenAnomaly, true },
            { "水たまりの異変を出す", SceneDebugAction::ShowPuddleAnomaly, true },
            { "西棟の天井の人影を出す（1面）", SceneDebugAction::ShowCeilingReflection, false },
        };
        for (const ActionButton& button : buttons)
        {
            if (button.SameLine)
            {
                ImGui::SameLine();
            }
            if (ImGui::Button(button.Label))
            {
                scene->RequestDebugAction(button.Action);
            }
        }
        ImGui::TextDisabled("操作は次のゲーム更新開始時に安全に実行されます。");
        ImGui::Separator();
    }

    // シェーダーのデバッグ表示の選択と、水たまりのメッシュのうちこのフレームに描いた数（細かさごと）
    void DrawShaderDebugView(Core::Game* game)
    {
        // 表示の順番は common.hlsl のデバッグ表示番号に合わせている。
        static constexpr auto debugViews = []
        {
            std::array<const char*, ShaderDebugView::Count> labels{};
            labels[ShaderDebugView::Final] = "Final";
            labels[ShaderDebugView::Normal] = "World normals";
            labels[ShaderDebugView::FlashlightShadow] = "Flashlight shadow";
            labels[ShaderDebugView::Lighting] = "Lighting only";
            labels[ShaderDebugView::Puddle] = "Puddle mask + mesh LOD (green=near yellow=middle red=far)";
            labels[ShaderDebugView::Reflection] = "Floor reflection";
            labels[ShaderDebugView::WallDamp] = "Wall damp mask";
            labels[ShaderDebugView::LightTiles] = "Light tiles (lights per 16x16 tile)";
            labels[ShaderDebugView::Fullbright] = "Fullbright (照明・影・霧なしで全体を明るく)";
            labels[ShaderDebugView::PbrMaterial] = "PBR material (R=metallic G=roughness B=wet)";
            labels[ShaderDebugView::AmbientOcclusion] = "Ambient occlusion (SSAO)";
            labels[ShaderDebugView::FullbrightReflection] = "室内を明るく＋水たまりの反射";
            labels[ShaderDebugView::GrassLod] = "森の草LODを色で表示";
            return labels;
        }();
        ImGui::Combo("Shader debug view", &g_DebugViewMode,
            debugViews.data(), ShaderDebugView::Count);
        if (g_DebugViewMode == GrassLodDebugView)
        {
            ImGui::TextUnformatted("草のLOD  緑: 近距離 / 黄: 中距離 / 赤: 遠距離");
        }
        if (game == nullptr)
        {
            return;
        }
        // 画面の外の物は描いていない。細かさの番号は 3 = 近い、2 = 中くらい、1 = 遠い
        constexpr int NearLod = 3;
        constexpr int MiddleLod = 2;
        constexpr int FarLod = 1;
        for (Ground* ground : game->GetObjects<Ground>())
        {
            ImGui::Text("Puddle meshes: near %d / middle %d / far %d (total %d)",
                ground->GetDrawnWaterSurfaceCount(NearLod), ground->GetDrawnWaterSurfaceCount(MiddleLod),
                ground->GetDrawnWaterSurfaceCount(FarLod), ground->GetWaterSurfaceTotal());
        }
    }

    // 画面効果の値をまとめて切り替えるプリセット（1つのボタンで、上書きの値を全部入れ替える）
    struct VisualPreset
    {
        const char* Label;
        bool Bloom;
        bool VolumetricLight;
        float VolumetricIntensity;
        float BloomIntensity;
        float NoiseAmount;
        float VignetteStrength;
        float Exposure;
        float LensDistortion;
        float CorridorTension;
        float FilmGradeStrength;
        float LensDirtStrength;
        float SignalInterference;
        float WallDampStrength;
    };

    void ApplyVisualPreset(const VisualPreset& preset)
    {
        g_OverridePostProcess = true;
        g_EnableBloom = preset.Bloom;
        g_EnableNoise = true;
        g_EnableVolumetricLight = preset.VolumetricLight;
        g_VolumetricIntensity = preset.VolumetricIntensity;
        g_BloomIntensity = preset.BloomIntensity;
        g_NoiseAmount = preset.NoiseAmount;
        g_VignetteStrength = preset.VignetteStrength;
        g_Exposure = preset.Exposure;
        g_LensDistortion = preset.LensDistortion;
        g_CorridorTension = preset.CorridorTension;
        g_FilmGradeStrength = preset.FilmGradeStrength;
        g_LensDirtStrength = preset.LensDirtStrength;
        g_SignalInterference = preset.SignalInterference;
        g_WallDampStrength = preset.WallDampStrength;
    }

    // 見やすさ重視・雰囲気重視・怖さ重視・軽さ重視の4つ（2つずつ同じ行に並べる）
    void DrawVisualPresets()
    {
        static constexpr VisualPreset Presets[] =
        {
            // 名前                 ブルーム 光の筋 光の筋の強さ ブルーム ノイズ 周辺減光 露出 歪み 緊張 色調 汚れ 乱れ 壁の湿り
            { "Readable gameplay", true, false, 0.42f, 0.55f, 0.10f, 0.42f, 1.05f, 0.18f, 0.15f, 0.38f, 0.12f, 0.0f, 0.65f },
            { "Moody corridor", true, true, 0.58f, 0.78f, 0.18f, 0.62f, 0.98f, 0.32f, 0.45f, 0.62f, 0.22f, 0.18f, 1.0f },
            { "Scare showcase", true, true, 0.78f, 1.05f, 0.30f, 0.78f, 0.96f, 0.48f, 0.75f, 0.78f, 0.32f, 0.56f, 1.35f },
            { "Performance", false, false, 0.0f, 0.45f, 0.06f, 0.35f, 1.06f, 0.10f, 0.10f, 0.30f, 0.0f, 0.0f, 0.45f },
        };
        constexpr int PresetsPerRow = 2;
        ImGui::TextUnformatted("Visual presets");
        for (int index = 0; index < IM_ARRAYSIZE(Presets); ++index)
        {
            if (index % PresetsPerRow != 0)
            {
                ImGui::SameLine();
            }
            if (ImGui::Button(Presets[index].Label, ImVec2(PresetButtonWidth, 0.0f)))
            {
                ApplyVisualPreset(Presets[index]);
            }
        }
        ImGui::Separator();
    }

    // --- 技術の比較（発表・講評会用）：DDGI・トーンマッピング・影・反射を、その場で切り替え・調整し、なぜ入れたかを画面に出す

    // ACES の曲線（toneMapping.hlsli の AcesFilmic と同じ係数。Narkowicz 2015 の近似）
    float AcesCurve(float value)
    {
        constexpr float A = 2.51f;
        constexpr float B = 0.03f;
        constexpr float C = 2.43f;
        constexpr float D = 0.59f;
        constexpr float E = 0.14f;
        return std::clamp((value * (A * value + B)) / (value * (C * value + D) + E), 0.0f, 1.0f);
    }

    // トーンマッピングの曲線の、灰色の明るさでの値（toneMapPS.hlsl と同じ式）。横軸が HDR の明るさ、縦軸が画面の明るさ（0〜1）
    float ToneCurve(int mode, float value)
    {
        constexpr float AcesExposure = 0.85f;      // toneMapping.hlsli の ACES_EXPOSURE
        constexpr float LegacyAcesBlend = 0.28f;   // toneMapPS.hlsl の LEGACY_ACES_BLEND
        switch (static_cast<Effect::ToneMapMode>(mode))
        {
        case Effect::ToneMapMode::Aces:
            return AcesCurve(value * AcesExposure);
        case Effect::ToneMapMode::Reinhard:
        {
            const float exposed = value * AcesExposure;
            return std::clamp(exposed / (1.0f + exposed), 0.0f, 1.0f);
        }
        case Effect::ToneMapMode::Legacy:
            return std::clamp(value + (AcesCurve(value) - value) * LegacyAcesBlend, 0.0f, 1.0f);
        default:
            return std::clamp(value, 0.0f, 1.0f);
        }
    }

    // トーンマッピングの曲線を、ImGui の線で描いている（選んでいる曲線は太く）。1を超える明るさをどう丸めるかが見える
    void DrawToneCurves()
    {
        struct CurveStyle
        {
            int Mode;
            ImU32 Color;
            const char* Label;
        };
        const CurveStyle curves[] = {
            { static_cast<int>(Effect::ToneMapMode::Passthrough), IM_COL32(150, 150, 150, 255), "なし（1で切る）" },
            { static_cast<int>(Effect::ToneMapMode::Reinhard), IM_COL32(90, 170, 255, 255), "Reinhard" },
            { static_cast<int>(Effect::ToneMapMode::Aces), IM_COL32(255, 170, 60, 255), "ACES" },
        };
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const auto toScreen = [&](float input, float output)
        {
            return ImVec2(origin.x + input / ToneCurveMaxInput * ToneCurveWidth,
                origin.y + ToneCurveHeight - output * ToneCurveHeight);
        };
        drawList->AddRectFilled(origin, ImVec2(origin.x + ToneCurveWidth, origin.y + ToneCurveHeight), IM_COL32(18, 18, 22, 255));
        // 横軸の 1（ふつうの画像の明るさの上限）に縦の線
        drawList->AddLine(toScreen(1.0f, 0.0f), toScreen(1.0f, 1.0f), IM_COL32(80, 80, 80, 255));
        for (const CurveStyle& curve : curves)
        {
            std::array<ImVec2, ToneCurveSamples> points{};
            for (int index = 0; index < ToneCurveSamples; ++index)
            {
                const float input = ToneCurveMaxInput * static_cast<float>(index) / static_cast<float>(ToneCurveSamples - 1);
                points[static_cast<std::size_t>(index)] = toScreen(input, ToneCurve(curve.Mode, input));
            }
            const float thickness = curve.Mode == g_ToneMapMode ? ToneCurveSelectedThickness : ToneCurveThickness;
            drawList->AddPolyline(points.data(), ToneCurveSamples, curve.Color, ImDrawFlags_None, thickness);
        }
        ImGui::Dummy(ImVec2(ToneCurveWidth, ToneCurveHeight));
        bool first = true;
        for (const CurveStyle& curve : curves)
        {
            if (!first)
            {
                ImGui::SameLine();
            }
            first = false;
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(curve.Color), "[%s]", curve.Label);
        }
        ImGui::TextDisabled("横：HDR の明るさ（0〜6。縦の線が 1）　縦：画面の明るさ（0〜1）");
    }

    // GPU の時間を「GPU 1.23 ms」の形で、項目の横に出している（測れていなければ何も出さない）
    void DrawPassCost(Core::Game* game, GpuPass pass)
    {
        GpuTimer* gpuTimer = game == nullptr ? nullptr : game->GetGpuTimer();
        if (gpuTimer == nullptr)
        {
            return;
        }
        // これより短い時間は、この場面では動いていないとみなす（森では部屋の形がないので DDGI を使わない、など）
        constexpr float IdleMilliseconds = 0.005f;
        const GpuTiming timing = gpuTimer->GetTiming(pass);
        if (timing.Status == GpuTimingStatus::Skipped ||
            (timing.Status == GpuTimingStatus::Available && timing.Milliseconds < IdleMilliseconds))
        {
            ImGui::SameLine();
            ImGui::TextDisabled("（この場面では動いていない）");
        }
        else if (timing.Status == GpuTimingStatus::Available)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("GPU %.2f ms", timing.Milliseconds);
        }
    }

    void DrawTechniqueComparison(Core::Game* game)
    {
        if (!ImGui::CollapsingHeader("技術の比較（発表用）", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }
        ImGui::TextWrapped("切り替えると、その場で画面が変わる。上の「Pause gameplay while tuning」で、止めたまま見比べられる。");

        // 1. DDGI（間接光）
        ImGui::SeparatorText("間接光（DDGI）");
        ImGui::Checkbox("使う##ddgi", &g_GlobalIllumination);
        DrawPassCost(game, GpuPass::GlobalIllumination);
        ImGui::BeginDisabled(!g_GlobalIllumination);
        ImGui::SliderFloat("強さ##ddgi", &g_GIIntensity, 0.0f, MaxGIIntensitySlider, "%.2f");
        ImGui::EndDisabled();
        ImGui::TextWrapped(
            "なぜ：懐中電灯や照明の光は、壁や床で跳ね返って周りもうっすら照らす（間接光）。これがないと、光の当たらない所が"
            "真っ黒になり、部屋の広さや形が分からない。懐中電灯もちらつく照明も動くので、前もって焼き込む方法ではなく、"
            "毎フレーム計算する DDGI を選んだ。DirectX 11 にはレイトレーシングがないので、光線を部屋の形（壁の箱）に当てる計算に置き換えている。");

        // 2. トーンマッピング（ACES）
        ImGui::SeparatorText("トーンマッピング（ACES）");
        ImGui::RadioButton("ACES", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Aces));
        ImGui::SameLine();
        ImGui::RadioButton("Reinhard", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Reinhard));
        ImGui::SameLine();
        ImGui::RadioButton("HDRの前", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Legacy));
        ImGui::SameLine();
        ImGui::RadioButton("なし", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Passthrough));
        ImGui::Checkbox("自動露出（暗さに目が慣れる）", &g_AutoExposure);
        DrawPassCost(game, GpuPass::PostProcess);
        DrawToneCurves();
        ImGui::TextWrapped(
            "なぜ：電球の明るさと暗闇の差がとても大きいので、明るさを1で切らずに計算し（HDR）、最後に画面の0〜1へ丸める。"
            "丸めないと電球のまわりが白く平らに飛び、Reinhard は明るい所が灰色にくすむ。ACES は暗い所を締めたまま、"
            "明るい所をなめらかに白へ寄せるので、暗闇の怖さを保ちながら電球や懐中電灯の光が自然に見える。");

        // 3. 懐中電灯の影
        ImGui::SeparatorText("懐中電灯の影");
        ImGui::RadioButton("PCSS（柔らかい影）", &g_ShadowModeChoice, static_cast<int>(Tools::TechDemo::ShadowMode::Pcss));
        ImGui::SameLine();
        ImGui::RadioButton("硬い影", &g_ShadowModeChoice, static_cast<int>(Tools::TechDemo::ShadowMode::Hard));
        ImGui::SameLine();
        ImGui::RadioButton("なし##shadow", &g_ShadowModeChoice, static_cast<int>(Tools::TechDemo::ShadowMode::Off));
        DrawPassCost(game, GpuPass::Shadow);
        ImGui::TextWrapped(
            "なぜ：懐中電灯は手で持つ小さな光なので、物の根元の影はくっきり、離れた壁の影はぼやけるのが本物らしい。"
            "遮る物までの距離から、影の縁のぼかし幅を画素ごとに変えている（PCSS）。硬い影はどこも同じくっきりで作り物に見え、"
            "影がないと物が浮いて見える。");

        // 4. 水たまりの反射
        ImGui::SeparatorText("水たまりの反射");
        // レイトレを丸ごと つける／完全に消す（つけるを押すと、本編と同じ BVH のレイ反射に戻す）
        ImGui::TextUnformatted("レイトレーシング：");
        ImGui::SameLine();
        if (ImGui::RadioButton("つける##raytracing", g_RayTracingMaster))
        {
            g_RayTracingMaster = true;
            g_ReflectionChoice = static_cast<int>(Tools::TechDemo::ReflectionMethod::RoomRay);
            g_RayTracingChoice = true;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("完全に消す##raytracing", !g_RayTracingMaster))
        {
            g_RayTracingMaster = false;
        }
        ImGui::BeginDisabled(!g_RayTracingMaster);
        ImGui::RadioButton("レイ反射", &g_ReflectionChoice, static_cast<int>(Tools::TechDemo::ReflectionMethod::RoomRay));
        ImGui::SameLine();
        ImGui::RadioButton("SSR", &g_ReflectionChoice, static_cast<int>(Tools::TechDemo::ReflectionMethod::ScreenSpace));
        ImGui::SameLine();
        ImGui::RadioButton("キューブマップ", &g_ReflectionChoice, static_cast<int>(Tools::TechDemo::ReflectionMethod::CubeMap));
        ImGui::SameLine();
        ImGui::RadioButton("なし##reflection", &g_ReflectionChoice, static_cast<int>(Tools::TechDemo::ReflectionMethod::Off));
        DrawPassCost(game, GpuPass::Reflection);
        ImGui::TextWrapped(
            "なぜ：景色を2回描く平面反射は重いので、床のシェーダーの中で反射の光線を飛ばしている。SSR は画面に映っている物しか"
            "映せず、キューブマップは映る位置がずれる。レイ反射は、画面の外へ出た光線を部屋の形と小物の箱に当て、"
            "真上の電球や画面の外の扉も水面に映す。");
        ImGui::Checkbox("BVH のレイトレーシングで映す", &g_RayTracingChoice);
        ImGui::EndDisabled();
        ImGui::Text("三角形 %u  ノード %u  作り直し %u 回（最後 %.1f ミリ秒・別のスレッド）",
            g_RtTriangles, g_RtNodes, g_RtBuildCount, g_RtBuildMilliseconds);
        ImGui::Text("動いている物（2段目の TLAS）%u 個", g_RtDynamicInstances);
        ImGui::TextWrapped(
            "BVH：場面の壁・照明・扉の三角形を、箱の入れ子（BVH）に分けておき、反射の光線を本物の三角形に当てている"
            "（DirectX 12 の DXR が GPU の回路でやることを、DirectX 11 のシェーダーで書いた）。照明のパネルや棚の形がそのまま映り、"
            "外すと前の方式（部屋の形と箱）に戻る。");
        ImGui::TextWrapped(
            "完全に消す：BVH を作る処理と、床・水たまりの反射の光線をどちらも止め、床の反射を「なし」にする。"
            "2面の鏡は異変に使うので、部屋の形だけを映す前の方式で残る。");

        // 5. 霧
        ImGui::SeparatorText("霧");
        ImGui::Checkbox("霧を使う", &g_FogEnabled);
        ImGui::SameLine();
        if (ImGui::Button("本編の濃さに戻す##fog"))
        {
            g_FogEnabled = true;
            g_DistanceFogScale = 1.0f;
            g_HeightFogScale = 1.0f;
            g_MistScale = 1.0f;
            g_LightShaftScale = 1.0f;
        }
        ImGui::BeginDisabled(!g_FogEnabled);
        ImGui::SliderFloat("距離の霧##fog", &g_DistanceFogScale, 0.0f, MaxFogScaleSlider, "%.2f");
        ImGui::SliderFloat("床の近くの霧##fog", &g_HeightFogScale, 0.0f, MaxFogScaleSlider, "%.2f");
        ImGui::SliderFloat("流れるもや##fog", &g_MistScale, 0.0f, MaxFogScaleSlider, "%.2f");
        ImGui::SliderFloat("光の筋##fog", &g_LightShaftScale, 0.0f, MaxFogScaleSlider, "%.2f");
        ImGui::EndDisabled();
        ImGui::TextWrapped(
            "なぜ：遠くと足元を闇に溶かす霧と、懐中電灯の光の中で白く浮かぶもやで、見通しを狭めて怖さを出している。"
            "ただ、霧は反射の映り込みも薄めるので、外すと床のつやや水たまりにレイトレで映った照明・棚がどれだけ見えているかを確かめられる。"
            "倍率は 1 が本編の濃さ。");

        // 6. 壁・鉄・木・塗装の細かい凹凸（法線マップ）
        ImGui::SeparatorText("壁・鉄・木・塗装の細かい凹凸（法線マップ）");
        ImGui::Checkbox("画像の凹凸を貼る", &g_SurfaceDetailEnabled);
        ImGui::SameLine();
        if (ImGui::Button("本編の強さに戻す##surface"))
        {
            g_SurfaceDetailEnabled = true;
            g_ConcreteDetailStrength = 1.0f;
            g_MetalDetailStrength = 1.0f;
            g_WoodDetailStrength = 1.0f;
            g_PaintDetailStrength = 1.0f;
        }
        ImGui::BeginDisabled(!g_SurfaceDetailEnabled);
        ImGui::SliderFloat("コンクリート##surface", &g_ConcreteDetailStrength, 0.0f, MaxSurfaceDetailSlider, "%.2f");
        ImGui::SliderFloat("鉄##surface", &g_MetalDetailStrength, 0.0f, MaxSurfaceDetailSlider, "%.2f");
        ImGui::SliderFloat("木（木箱・机・扉）##surface", &g_WoodDetailStrength, 0.0f, MaxSurfaceDetailSlider, "%.2f");
        ImGui::SliderFloat("塗装（天井の照明）##surface", &g_PaintDetailStrength, 0.0f, MaxSurfaceDetailSlider, "%.2f");
        ImGui::EndDisabled();
        ImGui::TextWrapped(
            "なぜ：計算で作った汚れと凹凸は広い範囲のむらには向くが、コンクリートの気泡の穴・型枠のすじ、鉄の錆の膨れ・腐食の穴・擦れ傷、"
            "木の年輪・繊維・割れ、塗膜の剥げのような"
            "ミリ単位の細かさは、画素ごとの計算では重すぎて出せない。そこで細かい凹凸を画像（法線マップ・くぼみ・粗さ）に焼いておき、"
            "ワールドの位置から3方向に貼っている（UV のない箱の壁にも伸びずに貼れる）。外すと前の見た目に戻る。");
        ImGui::Separator();
    }

    // 自動露出・トーンマッピングの切り替えと、画面効果の値を1つずつ調整するスライダー（上書きをオンにしたときだけ操作できる）、
    // 画面効果の演出を試しに再生するボタン
    void DrawPostProcessControls(Effect::PostProcess& postProcess)
    {
        // 自動露出（画面の明るさを測って目の慣れを決める）は、上書きとは別にいつでも切り替えられる
        ImGui::Checkbox("Auto exposure (measure scene luminance)", &g_AutoExposure);
        ImGui::RadioButton("Tone map: ACES (HDR)", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Aces));
        ImGui::SameLine();
        ImGui::RadioButton("Legacy (before HDR)", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Legacy));
        ImGui::SameLine();
        ImGui::RadioButton("Reinhard", &g_ToneMapMode, static_cast<int>(Effect::ToneMapMode::Reinhard));
        ImGui::Checkbox("Override post process", &g_OverridePostProcess);
        ImGui::BeginDisabled(!g_OverridePostProcess);
        ImGui::Checkbox("Bloom compute", &g_EnableBloom);
        ImGui::Checkbox("Film noise", &g_EnableNoise);
        ImGui::Checkbox("Volumetric light", &g_EnableVolumetricLight);
        // スライダーの範囲（下限〜上限）は、見た目が壊れない調整の幅
        ImGui::SliderFloat(
            "Volume intensity", &g_VolumetricIntensity, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Bloom", &g_BloomIntensity, 0.0f, MaxBloomSlider, "%.2f");
        ImGui::SliderFloat("Noise", &g_NoiseAmount, 0.0f, MaxNoiseSlider, "%.3f");
        ImGui::SliderFloat("Vignette", &g_VignetteStrength, 0.0f, MaxVignetteSlider, "%.2f");
        ImGui::SliderFloat("Exposure", &g_Exposure,
            Effect::PostProcess::MinimumSceneExposure, Effect::PostProcess::MaximumSceneExposure, "%.3f");
        ImGui::SliderFloat("Lens distortion", &g_LensDistortion, 0.0f, Effect::PostProcess::MaxLensDistortionStrength, "%.2f");
        ImGui::SliderFloat("Corridor tension", &g_CorridorTension, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Filmic split tone", &g_FilmGradeStrength, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Lens dirt bloom", &g_LensDirtStrength, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Signal interference", &g_SignalInterference, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Wall dampness", &g_WallDampStrength, 0.0f, MaxWallDampSlider, "%.2f");

        if (ImGui::Button("Bloom pulse"))
        {
            postProcess.TriggerBloomPulse(TestBloomPeak, TestBloomSeconds);
        }
        ImGui::SameLine();
        if (ImGui::Button("Horror pulse"))
        {
            postProcess.TriggerHorrorPulse(TestHorrorStrength, TestHorrorSeconds);
        }
        ImGui::SameLine();
        if (ImGui::Button("Lens moisture"))
        {
            postProcess.TriggerLensMoisture(TestLensMoistureStrength, TestLensMoistureSeconds);
        }
        ImGui::EndDisabled();
    }
}
#endif

// デバッグ画面の中身を作って描いている（性能・カリング・2面の進行・表示の切り替え・画面効果の調整）。区切りごとの中身は上の関数
void Debug::UI::Draw(Effect::PostProcess& postProcess)
{
#if defined(ENABLE_IMGUI)
    if (!g_Initialized)
    {
        return;
    }

    if (g_Visible)
    {
        ImGui::SetNextWindowSize(ImVec2(PanelWidth, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("SIGNAL LOST - Runtime Tuning", &g_Visible);
        ImGui::Text("F1: close tuning panel");
        ImGui::Checkbox(
            "Pause gameplay while tuning", &g_PauseGameplay);

        Core::Game* game = Core::Game::GetInstance();
        // 発表で一番使うので、技術の比較を一番上に置いている
        DrawTechniqueComparison(game);
        DrawPerformanceSection(game);
        DrawSceneStats(game);
        DrawStage2EventSection(game);
        DrawShaderDebugView(game);
        DrawVisualPresets();
        DrawPostProcessControls(postProcess);
        ImGui::End();
    }

    // ImGuiの描画データを作り、バックバッファへ直接描いている（画面効果の後なので、ぼかしなどが掛からない）
    ImGui::Render();
    Renderer::SetBackBufferRenderTarget();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
#else
    (void)postProcess;
#endif
}

// WindowsのメッセージをImGuiへ渡している。デバッグ画面を開いていて、ImGuiがそのメッセージを使ったときだけtrueを返している
bool Debug::UI::HandleWindowMessage(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
#if defined(ENABLE_IMGUI)
    if (g_Initialized &&
        ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam))
    {
        return g_Visible;
    }
#else
    (void)window;
    (void)message;
    (void)wParam;
    (void)lParam;
#endif
    return false;
}

// デバッグ画面を開いているかを返している
bool Debug::UI::IsVisible()
{
#if defined(ENABLE_IMGUI)
    return g_Visible;
#else
    return false;
#endif
}

// デバッグ画面を開いていて、ゲームを止める設定のときだけtrueを返している
bool Debug::UI::ShouldPauseGameplay()
{
#if defined(ENABLE_IMGUI)
    return g_Visible && g_PauseGameplay;
#else
    return false;
#endif
}

// タイルの深度の範囲で光源を絞るかを返している（ImGuiを外したビルドは常に絞る）
bool Debug::UI::IsGlobalIlluminationEnabled()
{
#if defined(ENABLE_IMGUI)
    return g_GlobalIllumination;
#else
    return true;
#endif
}

float Debug::UI::GetGlobalIlluminationIntensity()
{
#if defined(ENABLE_IMGUI)
    return g_GIIntensity;
#else
    return 1.0f;
#endif
}

int Debug::UI::GetGIUpdateFrames()
{
#if defined(ENABLE_IMGUI)
    return g_GIUpdateFrames;
#else
    return Effect::GIUpdateSettings::DefaultFrames;
#endif
}

bool Debug::UI::IsTileDepthBoundsEnabled()
{
#if defined(ENABLE_IMGUI)
    return g_TileDepthBounds;
#else
    return true;
#endif
}

// カリングの結果を受け取り、デバッグ画面で表示できるように覚えている
void Debug::UI::SetCullingStats(
    unsigned int mainDrawn,
    unsigned int mainCulled,
    unsigned int shadowDrawn,
    unsigned int shadowCulled,
    unsigned int reflectionDrawn)
{
    g_MainDrawn = mainDrawn;
    g_MainCulled = mainCulled;
    g_ShadowDrawn = shadowDrawn;
    g_ShadowCulled = shadowCulled;
    g_ReflectionDrawn = reflectionDrawn;
}

void Debug::UI::SetRayTracingStats(
    unsigned int triangles,
    unsigned int nodes,
    float buildMilliseconds,
    unsigned int buildCount,
    unsigned int dynamicInstances)
{
    g_RtTriangles = triangles;
    g_RtNodes = nodes;
    g_RtBuildMilliseconds = buildMilliseconds;
    g_RtBuildCount = buildCount;
    g_RtDynamicInstances = dynamicInstances;
}
