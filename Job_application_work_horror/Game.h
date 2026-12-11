// ============================================================================
// ファイルの役割: ゲーム全体のObjectの所有、更新と描画の順番、シーンの切り替えをまとめて管理している。
// 主な技術: RAII、unique_ptr、Objectの追加・削除の後回し、シングルトン、決まった更新順
// ============================================================================

#pragma once

#include <algorithm>
#include <vector>
#include <memory>
#include <string>
#include <optional>
#include <utility>

#include "Camera.h"
#include "Renderer.h"
#include "Object.h"
#include "GameState.h"
#include "GameSettings.h"
#include "PauseMenu.h"
#include "ObjectManager.h"
#include "Sound.h"
#include "Utility.h"
// ゲームのシーン（タイトル・1面・2面・リザルト）
enum class SceneName
{
    Title,
    Stage,
    Stage2,
    Result,
    // 外の森（1面の前）。タイトルで1面を選ぶか、--forest で起動するか、デバッグ画面のボタンから開く（研究所の玄関から1面へ入る）
    Forest,
    // 1面の前の導入（研究棟からの受信記録と、目的・操作の説明）。タイトルで1面を選ぶと、ここを通って1面へ進む
    Intro,
    Stage3
};

class Scene;

// 描画の仕組みは Game.cpp・GameRendering.cpp だけが中身を使うので、ここでは名前だけを知らせ、unique_ptr で持っている。
// 中身（各ヘッダー）を Game.h で読まないことで、描画のクラスを1つ変えても、Game.h を読む全てのファイルを作り直さずに済む
// （値で持っていたころは、DDGIVolume に変数を1つ足しただけで並びが変わり、作り直されていない .obj との食い違いで落ちた）。
// 使う側は、必要なヘッダー（PostProcess.h など）を自分で読む。
namespace Effect
{
    class PostProcess;
    class ShadowMap;
    class ReflectionProbe;
    class PointShadowMap;
    class FigureVolumes;
    class AmbientOcclusion;
    class DDGIVolume;
    class RayTracingScene;
    class LightShafts;
    class ScreenSpaceReflection;
    class SheenHistory;
    class SurfaceTextures;
    class TiledLighting;
}
class GpuTimer;

namespace Core
{
    // ゲームループの一番上にあるクラス。
    // SceneとObjectの所有権はGameがunique_ptrで持ち、外へ返す生ポインタは
    // 「参照するだけ」のものとして扱っている。シーンの切り替えとObjectの追加・削除は更新ループの後にまとめて行い、
    // vectorを順に処理している途中で、持ち主の入れ物が変わらないようにしている。
    class Game
    {
    private:
        // Game自身と今のSceneは、それぞれ1か所だけが所有している。明示的なdeleteはしていない。
        static std::unique_ptr<Game> m_Instance;

        // 今のシーン、プレイヤーの視点のカメラ、画面効果、影、水面の反射、タイルベースライティング
        std::unique_ptr<Scene> m_Scene;
        Camera m_Camera;
        std::unique_ptr<Effect::PostProcess> m_PostProcess;
        std::unique_ptr<Effect::ShadowMap> m_ShadowMap;
        // 水面の反射と方式別の計測で使う、キューブマップとSSR
        std::unique_ptr<Effect::ReflectionProbe> m_ReflectionProbe;
        // PBRの金属や濡れた面に映す景色（環境マップ）。カメラの位置から1フレームに1面ずつ撮り直し、t14 で読ませている
        std::unique_ptr<Effect::ReflectionProbe> m_EnvironmentProbe;
        // 揺れる裸電球（2面）の影。電球から6方向を撮った「電球からの距離」のキューブマップで、t2 で読ませている
        std::unique_ptr<Effect::PointShadowMap> m_PointShadowMap;
        // 一瞬だけ強く光る点光源（森の稲光）の影の頼み：位置・光の届く範囲と、このフレームに頼まれたか（描いたら外す）
        DirectX::SimpleMath::Vector3 m_EventShadowLightPosition = DirectX::SimpleMath::Vector3::Zero;
        float m_EventShadowLightRange = 0.0f;
        bool m_EventShadowLightRequested = false;
        // 鏡と水たまりにだけ映る人の形の距離場（3Dテクスチャ）
        std::unique_ptr<Effect::FigureVolumes> m_FigureVolumes;
        // 画面空間の環境遮蔽（SSAO）。本描画の直前に深度プリパスの深度から作り、t15 で読ませている
        std::unique_ptr<Effect::AmbientOcclusion> m_AmbientOcclusion;
        // DDGI：壁や床で跳ね返った間接光（プローブの格子と、画面の間接光の画像）
        std::unique_ptr<Effect::DDGIVolume> m_GlobalIllumination;
        // 反射のレイトレーシング：場面の三角形の BVH（t20〜t22。床・水たまり・鏡の反射の光線を本物の形に当てる）
        std::unique_ptr<Effect::RayTracingScene> m_RayTracing;
        std::unique_ptr<Effect::LightShafts> m_LightShafts;
        unsigned int m_EnvironmentQualityFrame = 0;
        std::unique_ptr<Effect::ScreenSpaceReflection> m_ScreenSpaceReflection;
        // 床のつや（粗い反射）を時間方向に混ぜるための、前のフレームの反射の色（t27）
        std::unique_ptr<Effect::SheenHistory> m_SheenHistory;
        // 壁のコンクリートと鉄の細かい凹凸の画像（法線マップ・くぼみ・粗さ。t28・t29）
        std::unique_ptr<Effect::SurfaceTextures> m_SurfaceTextures;
        std::unique_ptr<Effect::TiledLighting> m_TiledLighting;
        // 毎フレームObjectから集める点光源。確保し直しを避けるため、同じvectorを使い回している。
        std::vector<ENVIRONMENT_POINT_LIGHT> m_FramePointLights;
        // 描画の段階ごとのGPU時間の計測、音、音の初期化に成功したか
        std::unique_ptr<GpuTimer> m_GpuTimer;
        Sound m_Sound;
        bool m_SoundReady = false;
        // 次に今いる場所の広さを測って、音の響き方（反響）を決め直すまでの秒数（ReverbProbe）
        float m_ReverbProbeTimer = 0.0f;
        // 聞き手のまわりがふさがれている度合い（SetListenerMuffle）
        float m_ListenerMuffle = 0.0f;

        // 全Objectの持ち主と、予約されたシーンの切り替え先
        ObjectManager m_ObjectManager;
        std::optional<SceneName> m_PendingScene;

        // プレイの進行と成績、設定、今のシーン
        GameState m_State;
        GameSettings m_Settings;
        SceneName m_CurrentScene = SceneName::Title;
        // 影を何フレーム目に描き直すかの数え方
        unsigned int m_ShadowFrameIndex = 0;
        // ポーズメニュー
        PauseMenu m_PauseMenu;

        // シーンを実際に切り替えている（前のシーンのObjectを全部解放してから、新しいシーンを作っている）
        void ChangeScene(SceneName sName);
        // ベスト記録を読み込む・保存する
        void LoadBestRecord();
        bool SaveBestRecord() const;
        // 音量の設定を反映している（ポーズ中は小さくしている）
        void ApplyAudioVolume(bool paused);
        // 明るさ・演出の強さ・視点の感度を、PostProcessとCameraへ反映している。
        void ApplyVisualSettings();
        // ポーズメニューの開閉と操作を処理している
        void UpdatePauseMenu();
        // --- 1フレームの描画の段階（GameRendering.cpp）。Draw から順に呼んでいる ---
        // デバッグ画面に出す、描いた数と省いた数
        struct DrawStats
        {
            unsigned int MainDrawn = 0;
            unsigned int MainCulled = 0;
            unsigned int ShadowDrawn = 0;
            unsigned int ShadowCulled = 0;
            unsigned int ReflectionDrawn = 0;
        };
        void PrepareFrameState(int quality);
        void SubmitReflectionProps();
        void RunGpuSimulations(ID3D11DeviceContext* context);
        void CollectFramePointLights();
        void DrawShadowPass(ID3D11DeviceContext* context, DrawStats& stats);
        void DrawBulbShadowPass(ID3D11DeviceContext* context, int quality);
        bool HasWetFloor() const;
        void DrawReflectionProbe(ID3D11DeviceContext* context, bool useCubeMap, bool hasWetFloor, DrawStats& stats);
        void DrawEnvironmentProbe(ID3D11DeviceContext* context, int quality, bool hasWetFloor);
        void DrawDepthPrepass();
        void ComputeAmbientOcclusion(ID3D11DeviceContext* context, bool enabled);
        void ComputeGlobalIllumination(ID3D11DeviceContext* context, bool enabled);
        bool ComputeLightShafts(ID3D11DeviceContext* context, bool enabled);
        void DrawMainSceneObjects(DrawStats& stats);

        // 聞き手と音源の間にある壁・閉じた扉の量（0〜1）を返している。
        float ComputeSoundOcclusion(
            const DirectX::SimpleMath::Vector3& listener,
            const DirectX::SimpleMath::Vector3& emitter);

    public:
        Game();
        ~Game();

        // 描画デバイスを初期化できなかった場合はfalseを返している。
        static bool Init();
        // 1フレーム分の入力・Scene・Objectの更新と、後回しにしていた追加・削除・シーンの切り替えを行っている。
        static void Update();
        // 影・反射などの事前の描画、本描画、ポストプロセス、HUDの順に描いている（GameRendering.cpp）。
        static void Draw();
        // 別のウィンドウへ切り替えたときに呼ばれ、遊んでいる途中ならポーズメニューを開いてゲームと音を止めている。
        static void OnFocusLost();
        // 全Objectとシーン、描画・音の仕組みを解放している
        static void Uninit();

        // Sceneが持っている補助カメラ（監視カメラなど）の視点で、今の3D Objectだけを描いている。
        void DrawWorldForAuxiliaryCamera(Camera& camera);

        // Gameのただ1つのインスタンスを返している
        static Game* GetInstance();

        // 今のシーンを返している（所有権は渡さない）
        Scene* GetScene() const
        {
            return m_Scene.get();
        }

        // シーンの切り替えを予約している。実際の切り替えはUpdateの最後に行うため、
        // Objectの更新中に呼んでも安全。同じフレームの2回目以降の予約は無視している。
        void RequestSceneChange(SceneName sName);
        SceneName GetCurrentSceneName() const { return m_CurrentScene; }

        // 音の初期化に失敗したPCでも、ゲームを止めずに続けられる安全な再生の窓口。
        // pitchは再生速度（1で元の高さ）、volumeは音量の倍率
        void PlayAudioCue(SOUND_LABEL label, float pitch = 1.0f, float volume = 1.0f)
        {
            if (m_SoundReady)
            {
                m_Sound.Play(label, pitch, volume);
            }
        }

        // ワールド上の位置から鳴らしている。カメラとの位置関係で、左右・距離・壁越しの聞こえ方が変わる。
        // minimumOcclusion を指定すると、壁がなくても天井越しのようにこもって聞こえる。
        void PlayAudioCueAt(
            SOUND_LABEL label,
            const DirectX::SimpleMath::Vector3& position,
            float pitch = 1.0f,
            float volume = 1.0f,
            float minimumOcclusion = 0.0f)
        {
            if (m_SoundReady)
            {
                // 聞き手がロッカーの中などにいる間は、すべての位置付きの音を、少なくともその分こもらせている
                m_Sound.PlayAt(label, position, pitch, volume, (std::max)(minimumOcclusion, m_ListenerMuffle));
            }
        }

        // 聞き手のまわりがふさがれている度合い（0〜1）。ロッカーに隠れている間は、扉越しにこもった音にしている
        void SetListenerMuffle(float muffle) { m_ListenerMuffle = muffle; }

        // デバッグ表示用。今鳴っている位置付きの音の数を返している。
        size_t GetActiveSpatialVoiceCount() const
        {
            return m_SoundReady ? m_Sound.GetActiveSpatialVoiceCount() : 0;
        }

        // 鳴っている音（ループする音）の大きさを変えている
        void SetAudioCueVolume(SOUND_LABEL label, float volume)
        {
            if (m_SoundReady)
            {
                m_Sound.SetVolume(label, volume);
            }
        }

        // 環境音のループなど、PlayAudioCueで鳴らした音を止めている。
        void StopAudioCue(SOUND_LABEL label)
        {
            if (m_SoundReady)
            {
                m_Sound.Stop(label);
            }
        }

        // --- Objectの生成・破棄・検索（実体はObjectManagerが所有している） ---
        // 名前で指定して破棄を予約している。
        void DestroyObj(const std::string& name);
        // 更新ループの中から生成したいときの予約。setupは生成した直後に呼ばれる。
        template<typename T, typename Setup>
        void RequestAddObject(Setup&& setup)
        {
            m_ObjectManager.RequestAddObject<T>(
                std::forward<Setup>(setup));
        }

        // 名前付きで生成している。配置後は戻り値を保持するか、GetObjで検索できる。
        template<typename T>
        T* CreateObj(const std::string& name)
        {
            return m_ObjectManager.CreateNamedObject<T>(name);
        }

        // 見つからなくてもよい場合の名前の検索（無い場合はnullptrを返している）。
        template<typename T>
        T* GetObj(const std::string& name)
        {
            return m_ObjectManager.FindNamedObject<T>(name);
        }

        // 指定した型のObjectをすべて返している。全Objectを調べるため、何度も使う場合は結果を覚えておいて使っている。
        template<typename T>
        std::vector<T*> GetObjects()
        {
            return m_ObjectManager.FindObjects<T>();
        }

        // --- プレイの進行と成績（GameStateに任せている） ---
        // 拾ったヒューズの数を増やしている・返している
        void AddItemCount()
        {
            m_State.AddItem();
        }

        int GetItemCount() const
        {
            return m_State.GetItemCount();
        }

        // 電力が戻ったかを記録している・返している
        void SetPowerRestored(bool restored)
        {
            m_State.SetPowerRestored(restored);
        }

        bool IsPowerRestored() const
        {
            return m_State.IsPowerRestored();
        }

        // ポーズメニューを開いているか
        bool IsPaused() const
        {
            return m_PauseMenu.IsOpen();
        }

        // --- 設定値（GameSettingsに任せている）。値はポーズメニューの段階の番号 ---
        int GetBrightnessLevel() const
        {
            return m_Settings.GetBrightnessLevel();
        }

        int GetEffectLevel() const
        {
            return m_Settings.GetEffectLevel();
        }

        int GetLookSensitivityLevel() const
        {
            return m_Settings.GetLookSensitivityLevel();
        }

        int GetVolumeLevel() const
        {
            return m_Settings.GetVolumeLevel();
        }

        int GetResolutionLevel() const
        {
            return m_Settings.GetResolutionLevel();
        }

        // falseのとき、Sceneは目的の文章と目的地の矢印を出さない。
        bool IsGuideEnabled() const
        {
            return m_Settings.IsGuideEnabled();
        }

        // ポーズメニューで選んでいる項目の番号を返している（HUDで強調して表示するのに使っている）。
        int GetPauseSettingIndex() const
        {
            return m_PauseMenu.GetSelectedIndex();
        }

        // --- リザルト画面・ベスト記録用の成績 ---
        // 前回クリアしたときのタイムと、今のプレイの経過時間
        float GetLastClearTimeSeconds() const
        {
            return m_State.GetLastClearTimeSeconds();
        }

        float GetRunTimeSeconds() const
        {
            return m_State.GetRunTimeSeconds();
        }

        // クリアの記録があるか、ベストタイム、ベストの捕まった回数、今のプレイで捕まった回数
        bool HasClearRecord() const
        {
            return m_State.HasClearRecord();
        }

        float GetBestClearTimeSeconds() const
        {
            return m_State.GetBestClearTimeSeconds();
        }

        int GetBestCaughtCount() const
        {
            return m_State.GetBestCaughtCount();
        }

        int GetCaughtCount() const
        {
            return m_State.GetCaughtCount();
        }

        // 前回のプレイがベストタイム・ベストの捕まった回数を更新したか
        bool IsLastRunBestTime() const
        {
            return m_State.IsLastRunBestTime();
        }

        bool IsLastRunBestCaught() const
        {
            return m_State.IsLastRunBestCaught();
        }

        // 捕まった回数を増やしている
        void RegisterCaught()
        {
            m_State.RegisterCaught();
        }

        // リザルト画面に出す成績と「今回の発見」の記録（異変を解いた数・パズルの失敗・充電器を使った回数・
        // 残された記録・読んだ壁の文字・聞いた録音・隠し部屋から脱出したか・2面で出た異変）
        void RegisterAnomalyHandled() { m_State.RegisterAnomalyHandled(); }
        void RegisterPuzzleMistake() { m_State.RegisterPuzzleMistake(); }
        void RegisterChargerUsed() { m_State.RegisterChargerUsed(); }
        int GetAnomaliesHandled() const { return m_State.GetAnomaliesHandled(); }
        int GetPuzzleMistakes() const { return m_State.GetPuzzleMistakes(); }
        int GetChargersUsed() const { return m_State.GetChargersUsed(); }
        void RegisterEvidenceCollected() { m_State.RegisterEvidenceCollected(); }
        int GetEvidenceCollected() const { return m_State.GetEvidenceCollected(); }
        void SetWallWritingsRead(int count) { m_State.SetWallWritingsRead(count); }
        int GetWallWritingsRead() const { return m_State.GetWallWritingsRead(); }
        void RegisterRecordingPlayed() { m_State.RegisterRecordingPlayed(); }
        int GetRecordingsPlayed() const { return m_State.GetRecordingsPlayed(); }
        void RegisterHiddenRoomEscaped() { m_State.RegisterHiddenRoomEscaped(); }
        bool IsHiddenRoomEscaped() const { return m_State.IsHiddenRoomEscaped(); }
        void SetStage2Anomalies(int first, int second) { m_State.SetStage2Anomalies(first, second); }
        int GetStage2FirstAnomaly() const { return m_State.GetStage2FirstAnomaly(); }
        int GetStage2SecondAnomaly() const { return m_State.GetStage2SecondAnomaly(); }

        // 一瞬だけ強く光る点光源（森の稲光など）に、揺れる裸電球と同じ影を付けている（光っている間だけ、Scene が毎フレーム頼む）。
        // 頼まれたフレームは、裸電球より優先して、その光の位置から6方向の影を撮る。position は点光源と同じ位置にすること
        void RequestEventShadowLight(const DirectX::SimpleMath::Vector3& position, float range)
        {
            m_EventShadowLightPosition = position;
            m_EventShadowLightRange = range;
            m_EventShadowLightRequested = true;
        }

        // --- 描画の仕組みへのアクセス。所有権はGameにあり、返すポインタは所有しない ---
        Camera* GetCamera()
        {
            return &m_Camera;
        }

        Effect::PostProcess* GetPostProcess()
        {
            return m_PostProcess.get();
        }

        // 床（Ground）が、プレイヤーの視点で描く間だけ履歴の描き先を付けるのに使う
        Effect::SheenHistory* GetSheenHistory()
        {
            return m_SheenHistory.get();
        }

        Effect::TiledLighting* GetTiledLighting()
        {
            return m_TiledLighting.get();
        }

        Effect::ShadowMap* GetShadowMap()
        {
            return m_ShadowMap.get();
        }

        GpuTimer* GetGpuTimer()
        {
            return m_GpuTimer.get();
        }
    };
}
