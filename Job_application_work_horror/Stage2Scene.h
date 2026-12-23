// ============================================================================
// ファイルの役割: 2面のループ廊下、謎解き、周回ごとに増える異変、クリアの条件を管理している。
// 主な技術: Sceneの処理を複数のファイルに分ける構成、有限状態機械、よく見て気づく謎解き、追われる演出
// ============================================================================

#pragma once

#include "Scene.h"
#include "InteractionSystem.h"
#include "Hud.h"
#include "QuietRecovery.h"
#include "SignalPuzzle.h"
#include "NoiseThreatSystem.h"
#include "ClockAnomaly.h"
#include "FalseDoorAnomaly.h"
#include "PortraitAnomaly.h"
#include "HandprintAnomaly.h"
#include "MirrorAnomaly.h"
#include "PuddleReflectionAnomaly.h"
#include "FootprintFollower.h"
#include "BreathHold.h"
#include "RadioStatic.h"
#include "KnockingAnomaly.h"
#include "UnseenPresenceAnomaly.h"
#include "ScratchAnomaly.h"
#include "ObservedScareSequence.h"
#include "CaughtSequence.h"
#include "FinalSequence.h"
#include "LightZoneProgress.h"
#include "PuzzleFeedback.h"
#include "BehindPresence.h"
#include "Stage2AnomalyPlan.h"
#include "TensionPulse.h"

#include "Stage2SceneConstants.h"
#include "Stage2Layout.h"
#include "Stage2Objective.h"

#include <array>
#include <cstddef>
#include <optional>
#include "CaptureMode.h"
#include <random>
#include <string>

class Player;
class ExitTrigger;
class Door;
class ShadowMan;
class FuseBox;
class Wall;
class BatteryItem;
class CeilingLight;

// 2面のシーン。同じ廊下を3周しながら異変を見つけ、信号盤を直し、最後の停電から走って逃げる。
// 処理はStage2Scene.cpp（初期化・更新）、Stage2ScenePuzzles.cpp（周回と謎解き）、Stage2SceneHorror.cpp（怖い演出）、
// Stage2SceneDraw.cpp（描画と目的表示）に分けている。
class Stage2Scene : public Scene
{
private:
    // 看板・ランプなどの小さな光源を設定している（タイルベースライティングで数を増やせるため）。
    void SetupPracticalLights();
    // 出口の扉の先の階段を、上の踊り場の奥へ向けて自動で上らせている（リザルト画面へ移る）
    void StartExitStairClimb(Player& player);
    // 目的表示の文章を選ぶために、今の状態を集めている（Stage2SceneDraw.cpp）。
    Stage2ObjectiveInput MakeObjectiveInput(bool confirmationPending) const;
    // 配置のファイルを読み直し、建物と、扉・照明などの置き場所を置き直している（Debug版の F5 と、ファイルが書き換わったとき）
    void ReloadPropLayout();

    // --- 1フレームの進行の段階（Stage2Scene.cpp。Update から順に呼んでいる） ---
    // 出口の階段を上らせ、脱出している間は追跡と影を止めている（脱出中なら true）
    bool UpdateExitEscape(Player& player);
    // デバッグ画面から頼まれた操作と、異変を探す周回にしてその異変を決める処理
    void RunPendingDebugAction(Player& player);
    bool ForceAnomalyLoop(Player& player, Stage2Anomaly anomaly);
    // 周回の切り替え・ヒント・知らせ・各タイマーと、心拍・呼吸
    void UpdateTimers(Player& player, float deltaTime);
    // しばらく進めていないときに、探すべき異変の近くの照明を揺らす
    void UpdateGuidancePulse(Door* corridorDoor);
    // 周回を進め、準備ができていれば最後の停電を始める
    void UpdateProgression(Player& player);
    // 照明の区画・各異変・時計の更新
    void UpdateAnomalies(Player& player, float deltaTime);
    void UpdateLockers();
    // 非常用充電器・残された記録・異常確認のスイッチ
    void UpdateEmergencyCharger(Player& player);
    void UpdateEvidence(Player& player);
    void UpdateConfirmationPanel(Door* corridorDoor);
    // 周回の進み具合・近くの照明の明るさ・危険度に合わせた画面効果と、扉のランプ
    void InitializeCorridorAtmosphere();
    void UpdateCorridorAtmosphere(Player& player, float deltaTime);
    void UpdateDoorIndicator(Door* corridorDoor);

    // 2面は同じ廊下を周回するたびに異変が追加される。
    // AdvanceLoopが周回の段階を進め、それぞれのUpdate関数が異変と謎解きを更新している。
    void Init();
    void Uninit();
    void AdvanceLoop(Player& player);
    // AdvanceLoop の中身：新しい周回の始めの状態に戻す・切り替わりの演出・壁の周回の印・1周目／2周目／最後の周の変化
    void ResetForNextLoop(Player& player);
    void PlayLoopStartFeedback();
    void UpdateCycleMarks();
    void ApplyFirstLoopChanges();
    void ApplySecondLoopChanges();
    void ApplyFinalLoopChanges();
    // 影を見てしまったときの照明の演出を始める／進める
    void StartObservedScare();
    void UpdateObservedScare(float deltaTime);
    // 最後の停電の演出と、その後の追跡を始める／進める
    void StartFinalSequence();
    void UpdateFinalSequence(float deltaTime);
    void UpdateFinalPursuit(float deltaTime);
    // UpdateFinalPursuit の段階：影の濡れた足跡／影が通り過ぎた照明を消す／近さに合わせた画面の乱れ／振動と画面の脈動
    void LeavePursuitFootprints(const ShadowMan& shadow);
    void SwitchOffPassedLights(const ShadowMan& shadow);
    void ApplyPursuitScreenEffects(float proximity, float dangerPulse);
    void PulsePursuitFeedback(float deltaTime, float proximity);
    // 捕まった演出を始める／進めて復帰させる
    void StartCaughtSequence(Player& player, CaughtSequence::Reason reason);
    void UpdateCaughtSequence(Player& player, float deltaTime);
    // 壁の引っかき傷を指定の範囲だけ見せる／照明の区画を通ったときの演出／傷の異変の更新
    void RevealScratchPieces(int first, int last, float emission);
    void UpdateLightZones(const Player& player);
    void UpdateScratchMessage(const Player& player, float deltaTime);
    // 肖像画の異変を更新している
    void UpdatePortraitAnomaly(const Player& player, float deltaTime);
    // 肖像画の絵の中の目（開き具合・瞳の向き・赤い光）を、毎フレーム絵のシェーダーへ渡している
    void UpdatePortraitEyes(float deltaTime);
    // 血の手形の異変：照らすと奥に次の手形が現れ、4つ目までたどると見つけたことになる
    void UpdateHandprintAnomaly(const Player& player, float deltaTime);
    // 鏡の異変：鏡をのぞくとすぐ後ろに人影が映り、振り返ると誰もいない（見つけたことになる）
    void UpdateMirrorAnomaly(const Player& player, float deltaTime);
    // 水たまりの異変：足元の水たまりをのぞくと向こう側の人影が水面にだけ映り、顔を上げると誰もいない（見つけたことになる）
    void UpdatePuddleAnomaly(const Player& player, float deltaTime);
    // 吊るした裸電球を揺さぶっている（異変や物音の演出に合わせて）
    void KickHangingBulbs(float strength);
    // 息を止めるボタン（Space か RB）を押しているか
    static bool IsBreathHoldPressed();
    // 誰かの濡れた足跡：2周目以降、水たまりから出ると、同じ水たまりから裸足の足跡が一歩ずつ後をついて来る
    void UpdateFootprintFollower(const Player& player, float deltaTime);
    // この周回で見つけるべき異変（Stage2AnomalyPlanが決めたもの）を見つけ終えたかを返している。
    bool IsRequiredAnomalyFound() const;
    // 見えない影の異変を更新している（携帯ラジオの雑音だけを頼りにやり過ごす）
    void UpdateUnseenPresence(Player& player, float deltaTime);
    // UpdateUnseenPresence の段階：懐中電灯が影の胸に当たっているか／水たまりの波紋と濡れた足跡／壁と床に落とす影だけの姿／すれ違えたときの演出
    bool IsUnseenPresenceLit(const Player& player, bool enabled) const;
    void UpdateUnseenFootsteps(bool enabled, UnseenPresenceAnomaly::Result result);
    void UpdateUnseenShadow(bool enabled, UnseenPresenceAnomaly::Result result, float deltaTime);
    void OnUnseenPresencePassed();
    // ノックの異変を更新している／耳を澄ませる位置を返している
    void UpdateKnockingAnomaly(const Player& player, float deltaTime);
    DirectX::SimpleMath::Vector3 GetKnockListenPoint() const;
    // Draw の中身：ロッカーの中の見え方・右上の状態パネル・目的地の矢印が指す所・始まりと周回のカード・画面の暗転
    void DrawHidingView(const Player& player);
    void DrawStatusPanel(float threatRate);
    DirectX::SimpleMath::Vector3 SelectGuideTarget(bool confirmationPending) const;
    void DrawIntroAndLoopCards();
    void DrawScreenFades();
    // 偽の扉の異変を更新している／偽の扉の表示と位置を切り替えている
    void UpdateFalseDoorAnomaly(const Player& player);
    void SetFalseDoorState(bool visible, bool rightSide);
    // 周回に合わせて時計の針を決める／針を動かす／ライトを消して見たかを調べている
    void ConfigureClockForLoop();
    void UpdateClock(float deltaTime);
    void UpdateClockObservation();
    // パズルの間違いを記録している（種類によって知らせる文章が変わる）
    void RegisterPuzzleMistake(int type);
    // 足音の危険度と、足音を追う影を更新している
    void UpdateNoiseThreat(Player& player, float deltaTime);
    // UpdateNoiseThreat の中身：危険度を下げて影を消す・足音で上げ下げ・影が近いと上げる（捕まると true）・
    // 静かにして振り切る・背後に影を出す・信号盤のやり直し（やり直すと true）・照明の明滅の警告
    void FadeOutNoiseThreat(float deltaTime);
    void AddFootstepThreat(const Player& player, float deltaTime, bool signalStealthActive);
    bool UpdateNoiseStalkerProximity(Player& player);
    void UpdateQuietRecovery(const Player& player, float deltaTime);
    void TrySpawnNoiseStalker(const Player& player);
    bool ResetSignalPuzzleOnNoise(bool signalStealthActive);
    void TriggerThreatWarning(const Player& player);
    // 信号盤パズル・信号盤の段階で背後から来る影・信号盤の照明の状態・パズルのやり直し
    void UpdateSignalPuzzle();
    // UpdateSignalPuzzle の中身：操作された信号盤の受け付け・順番違い・順番どおり・3つそろった・背後の影・目印の色
    void AcceptActivatedSignal();
    void OnSignalWrongOrder();
    void OnSignalAccepted(int signalIndex, bool completed);
    void CompleteSignalPuzzle();
    void SpawnSignalStalker();
    void UpdateSignalMarkers(bool puzzleActive);
    void UpdateSignalStalker();
    void ApplySignalLightingState();
    void ResetSignalPuzzle();
    // 背後の気配を更新している／今出してよい状況か
    void UpdateBehindPresence(Player& player, float deltaTime);
    bool IsBehindPresenceAllowed() const;
    // ロッカーに隠れている間の、足音の影の振る舞い。trueを返したらUpdateNoiseThreatを終えている。
    bool UpdateHiddenFromStalker(Player& player, float deltaTime);
    // UpdateHiddenFromStalker の段階：隠れた瞬間（近すぎれば見つかる、離れていれば探しに来る）／探している影の息づかいとロッカーに触れる音／影があきらめて去る
    void BeginLockerSearch(Player& player, ShadowMan& shadow);
    void PlaySearcherPresence(const Player& player, const ShadowMan& shadow, float searcherDistance, float deltaTime);
    void OnHiddenStalkerLeft(ShadowMan& shadow);
    // 今の危険度（0〜1）を返している。足音の危険度・最後の追跡の影・足音の影までの距離から求めている。
    // includeMistakes が true のときは、1・2周目の観察の間違いの回数も含めている（画面の危険ゲージ用）。
    float ComputeThreatRate(const Player& player, bool includeMistakes) const;
    // 危険度に合わせて、自分の心拍音と呼吸音を鳴らしている（Stage2SceneHorror.cpp）。
    void UpdateTensionPulse(const Player& player, float deltaTime);

    // 配置で作った、進行で使うObject
    Stage2Objects m_Objects;
    // 配置のファイルを読み直した結果の知らせ（目的の欄に、残りの秒数だけ出す）と、ファイルの見張り
    std::string m_LayoutNotice;
    float m_LayoutNoticeTimer = 0.0f;
    PropLayoutFile::FileChangeWatcher m_LayoutWatcher;

    // プレイヤーが見ている調べる対象と、画面へ出す案内を分けて管理している。
    InteractionSystem m_InteractionSystem;
    // HUD、息を潜める操作、信号盤パズル、足音の危険度、各異変、各演出の状態クラス
    Hud m_Hud;
    QuietRecovery m_QuietRecovery;
    SignalPuzzle m_SignalPuzzle;
    NoiseThreatSystem m_NoiseThreatSystem;
    ClockAnomaly m_ClockAnomaly;
    FalseDoorAnomaly m_FalseDoorAnomaly;
    PortraitAnomaly m_PortraitAnomaly;
    HandprintAnomaly m_HandprintAnomaly;
    MirrorAnomaly m_MirrorAnomaly;
    // 鏡の中にだけ映る人影の見え方（0〜1。現れるときと見つけて消えるときに滑らかに変えている。鏡のシェーダーへ渡す）
    float m_MirrorFigureVisibility = 0.0f;
    PuddleReflectionAnomaly m_PuddleAnomaly;
    FootprintFollower m_FootprintFollower;
    // ロッカーに隠れている間の、息を止める操作
    BreathHold m_BreathHold;
    // 影が近いと鳴る携帯ラジオの雑音
    RadioStatic m_RadioStatic;
    // ロッカーの前を探している影の、次に息づかいを鳴らすまでの秒数と、ロッカーに触れたか
    float m_SearcherSoundTimer = 0.0f;
    bool m_SearcherTouchedLocker = false;
    // 最後の追跡で、影が前のフレームにいた位置・次の足跡までの距離・次は右足か
    DirectX::SimpleMath::Vector3 m_PursuitLastShadowPosition;
    float m_PursuitStepDistance = 0.0f;
    float m_PursuitStepSide = 1.0f;
    // 肖像画の絵の中の目の開き具合（0〜1）と、瞳の赤い光（0〜1）
    float m_PortraitEyeOpen = 0.0f;
    float m_PortraitEyeGlow = 0.0f;
    // この周回で、誰かの足跡をもう出したか（1周に1回だけ）
    bool m_FootprintFollowerUsedThisLoop = false;
    KnockingAnomaly m_KnockingAnomaly;
    UnseenPresenceAnomaly m_UnseenPresence;
    // 見えない影の足跡は、追従する別の影と混同せず、実際の位置から残す。
    DirectX::SimpleMath::Vector3 m_UnseenLastStep{};
    bool m_UnseenHasStep = false;
    int m_UnseenWetSteps = 0;
    float m_UnseenFootSide = 1.0f;
    // 見えない影が壁と床に落とす影の見え方（0〜1。現れるときと消えるときに滑らかに変えている）
    float m_UnseenShadowVisibility = 0.0f;
    ScratchAnomaly m_ScratchAnomaly;
    ObservedScareSequence m_ObservedScareSequence;
    CaughtSequence m_CaughtSequence;
    FinalSequence m_FinalSequence;
    LightZoneProgress m_LightZoneProgress;
    PuzzleFeedback m_PuzzleFeedback;
    BehindPresence m_BehindPresence;
    // 自分の心拍と呼吸をいつ鳴らすか。
    TensionPulse m_TensionPulse;
    // 1周目・2周目にどの異変を探させるか。プレイごとにランダムに決めている。
    Stage2AnomalyPlan m_AnomalyPlan;
    // 背後の気配の間隔に使う乱数
    std::mt19937 m_PresenceRandom{ Tools::CaptureMode::MakeRandomSeed(Tools::CaptureMode::RandomSeed::Stage2Presence) };

    // timerが負なら実行していない、0以上なら対応する演出が進んでいる途中。
    // 何周目か（0〜3）
    int m_LoopCount = 0;
    // 色調と霧に渡す周回の深さ（0〜1）。周回が進むと、何周目かの割合へゆっくり近づけている
    float m_LoopDepth = 0.0f;
    // ロッカーに隠れて影に見失わせてから、影が去るまでの残り秒数（負なら見失わせていない）。
    float m_HiddenStalkerTimer = -1.0f;
    // 周回をすぐに続けて進めないための待ち時間
    float m_LoopCooldown = 0.0f;
    // 周回・充電器・記録・信号盤の一時的な知らせ。表示する文章はSelectStage2Objectiveが選んでいる。
    Stage2Notices m_Notices;
    // 見た目の演出に使う経過時間、周回の印の点滅、周回の切り替えの演出、進行が止まっている時間、案内の脈動の待ち時間
    float m_VisualTimer = 0.0f;
    float m_LoopBlinkTimer = 0.0f;
    float m_LoopTransitionTimer = -1.0f;
    float m_ProgressHintTimer = 0.0f;
    float m_GuidancePulseCooldown = 0.0f;
    // この周回で異常確認のスイッチを押したか、充電器を使ったか、記録を回収したか
    bool m_ConfirmationHandledThisLoop = false;
    bool m_ChargerHandled = false;
    bool m_EvidenceHandled[2] = { false, false };
    // 最後のイベントの準備ができたか、最後の出口が開けられるか
    bool m_FinalSequenceArmed = false;
    bool m_FinalDoorReady = false;
    // デバッグ画面から予約された操作。次に操作できるフレームで実行している。
    std::optional<SceneDebugAction> m_PendingDebugAction;

public:
    // コンストラクタでInitを、デストラクタでUninitを呼んでいる
    Stage2Scene();
    ~Stage2Scene();

    // 1フレーム分の進行を更新している
    void Update() override;
    // HUD・目的表示・監視映像などを描いている
    void Draw(Camera* camera) override;

    // デバッグ画面に進行の状態を渡している／デバッグ画面のボタンの操作を受け取っている
    bool TryGetDebugInfo(SceneDebugInfo& info) const override;
    void RequestDebugAction(SceneDebugAction action) override;
};
