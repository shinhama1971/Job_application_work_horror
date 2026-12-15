// ============================================================================
// ファイルの役割: 2面のHUD（目的・ヒント・状態パネル・目的地の方向・章のカード・暗転・ポーズ）を描いている。
// 主な技術: 状態に応じたUIの重ね方、描く順番の制御、目的表示の選択を別の関数に任せる設計
// ============================================================================

#include "Stage2Scene.h"
#include "MathUtility.h"

#include "BatteryItem.h"
#include "CeilingLight.h"
#include "Door.h"
#include "ExitTrigger.h"
#include "FuseBox.h"
#include "Game.h"
#include "Input.h"
#include "Player.h"
#include "ShadowMan.h"
#include "Wall.h"

#include <SimpleMath.h>
#include <algorithm>
#include <cmath>
#include <string_view>

using namespace DirectX::SimpleMath;

#include "Stage2SceneConstants.h"

namespace
{
    // 危険度の進み具合（息を潜める）を出し始める危険度
    constexpr float QuietRecoveryThreat = 0.25f;
    // 目的地の方向の先：出口の扉が見つからないときの扉の位置、偽の扉・時計・肖像画、
    // 確認のスイッチ、信号盤（青・黄・赤。この順に操作する）の位置
    const Vector3 FallbackDoorTarget(0.0f, -74.0f, 140.0f);
    const Vector3 FalseDoorTarget(-38.3f, -72.0f, 70.0f);
    const Vector3 ClockTarget(-38.0f, -70.0f, -25.0f);
    const Vector3 PortraitTarget(38.72f, -69.0f, -25.0f);
    const Vector3 ConfirmationPanelTarget(35.5f, -90.0f, 112.0f);
    const Vector3 BlueSignalTarget(35.5f, -90.0f, 82.0f);
    const Vector3 AmberSignalTarget(-35.5f, -90.0f, 18.0f);
    const Vector3 RedSignalTarget(35.5f, -90.0f, -108.0f);
    // 画面を暗くする強さ：周回が変わった瞬間のまばたき、脱出の演出の後半（捕まったときは Hud::CaughtDarkness）
    constexpr float LoopBlinkDarkness = 0.90f;
    constexpr float EscapeDarkness = 0.90f;
    // 脱出の演出のうち、暗くし始める進み具合と、暗くなりきるまでの幅
    constexpr float EscapeFadeStart = 0.36f;
    constexpr float EscapeFadeRange = 0.64f;
}


// 2面のHUDを、下から順に重ねて描いている（隠れている間の視界 → 普段のHUD → 状態パネル → 方向 → カード → 暗転 → ポーズ）
void Stage2Scene::Draw(Camera* camera)
{
    (void)camera;
    Core::Game* game = Core::Game::GetInstance();
    Player* player = m_Objects.player;
    if (player == nullptr)
    {
        return;
    }

    ExitTrigger* exit = m_Objects.exit;
    FuseBox* confirmationPanel =
        m_Objects.confirmationPanel;
    const bool confirmationPending =
        confirmationPanel != nullptr &&
        !confirmationPanel->IsActivated() &&
        IsRequiredAnomalyFound();
    // どの目的・知らせ・ヒントを出すかの優先順位は、SelectStage2Objectiveにまとめている。
    const std::string_view objective =
        SelectStage2Objective(MakeObjectiveInput(confirmationPending));

    // 右上の状態パネルを出すときは、電池の知らせと「記録」をその下へずらして重ならないようにしている。
    const bool showStatusPanel =
        game->IsGuideEnabled() &&
        m_VisualTimer >= Hud::ChapterCardSeconds &&
        !m_CaughtSequence.IsActive() &&
        (exit == nullptr || !exit->IsEscaping());
    m_Hud.SetTopRightOffset(showStatusPanel ? Hud::Stage2StatusReservedHeight : 0.0f);

    // 目的表示なしの設定では、何をすべきかを説明しない静かな画面にしている。
    // ロッカーの中では、扉のすき間以外を暗くしている（目的表示はその上に重ねて読めるようにしている）。
    if (player->IsHiding())
    {
        DrawHidingView(*player);
    }
    // 普段のHUD（2面はヒューズがないので-1を渡している）。右上の電波は、影の危険度で本数を減らしている
    const float threatRate = ComputeThreatRate(*player, true);
    // 死亡演出の間は、電波を0本（圏外）まで落としてから画面のノイズへつなげている
    m_Hud.SetSignalThreat(m_CaughtSequence.IsActive() ? 1.0f : threatRate);
    m_Hud.Draw(*player, -1, m_InteractionSystem.GetPrompt(),
        game->IsGuideEnabled() ? objective : std::string_view{});
    if (showStatusPanel)
    {
        DrawStatusPanel(threatRate);
    }
    // 目的地の方向：普段は奥の扉、異変を探す間はその場所、確認のスイッチや信号盤の段階ではその位置
    if (m_VisualTimer >= Hud::ChapterCardSeconds &&
        !m_CaughtSequence.IsActive() &&
        (exit == nullptr || !exit->IsEscaping()))
    {
        m_Hud.DrawObjectiveGuide(
            *camera, player->GetPosition(), SelectGuideTarget(confirmationPending));
    }
    DrawIntroAndLoopCards();
    DrawScreenFades();

    // ポーズ中はポーズメニューを重ねている（2階として表示）
    if (game->IsPaused())
    {
        m_Hud.DrawPause(
            game->GetBrightnessLevel(),
            game->GetEffectLevel(),
            game->GetLookSensitivityLevel(),
            game->GetVolumeLevel(),
            game->IsGuideEnabled(),
            game->GetResolutionLevel(),
            game->GetPauseSettingIndex(),
            2,
            game->GetRunTimeSeconds(),
            game->GetCaughtCount());
    }
}

// ロッカーの中の見え方（足音の影が近いほど、すき間の縁を赤くしている）
void Stage2Scene::DrawHidingView(const Player& player)
{
    float hidingDanger = 0.0f;
    ShadowMan* stalker = m_Objects.noiseShadow;
    if (stalker != nullptr && stalker->IsActive())
    {
        Vector3 toStalker = stalker->GetPosition() - player.GetPosition();
        toStalker.y = 0.0f;
        // 足音の影が近いほど、すき間の縁を赤くしている（この距離から、この幅で遠ざかるほど弱く）
        constexpr float HidingDangerNearDistance = 20.0f;
        constexpr float HidingDangerRange = 80.0f;
        hidingDanger = MathUtility::Proximity(toStalker.Length(), HidingDangerNearDistance, HidingDangerRange);
    }
    m_Hud.DrawHidingView(m_VisualTimer, hidingDanger,
        m_BreathHold.GetBreath(), m_BreathHold.IsHolding(), m_BreathHold.GetExposure());
}

// 右上の状態パネル（周回・危険度・信号盤の段階）と、息を潜めて振り切る進み具合
void Stage2Scene::DrawStatusPanel(float threatRate)
{
    m_Hud.DrawStage2Status(
        m_LoopCount, threatRate, m_FinalDoorReady,
        m_SignalPuzzle.GetStep(),
        m_LoopCount >= Stage2FinalLoopCount && !m_SignalPuzzle.IsComplete());
    // 危険度があるとき・息を潜めている間だけ、その進み具合を出している
    if (m_LoopCount < Stage2FinalLoopCount && !m_ObservedScareSequence.IsActive() &&
        !m_FinalSequence.IsPursuitActive() &&
        !m_FinalSequence.IsSequenceActive() &&
        m_LoopTransitionTimer < 0.0f &&
        (m_NoiseThreatSystem.GetThreat() > QuietRecoveryThreat ||
            m_QuietRecovery.progress > 0.0f ||
            m_QuietRecovery.successNotice > 0.0f || m_QuietRecovery.cooldown > 0.0f))
    {
        m_Hud.DrawQuietRecovery(
            m_QuietRecovery.progress / QuietRecovery::RequiredSeconds,
            m_QuietRecovery.cooldown, m_QuietRecovery.successNotice > 0.0f,
            m_QuietRecovery.tooClose);
    }
}

// 目的地の方向の矢印が指す所を選んでいる
Vector3 Stage2Scene::SelectGuideTarget(bool confirmationPending) const
{
    Door* finalDoor = m_Objects.door;
    Vector3 guideTarget = finalDoor != nullptr
        ? finalDoor->GetPosition()
        : FallbackDoorTarget;
    const Stage2Anomaly requiredAnomaly = m_AnomalyPlan.GetRequired(m_LoopCount);
    if (requiredAnomaly != Stage2Anomaly::None && !IsRequiredAnomalyFound())
    {
        // 探すべき異変の場所を指している（偽の扉・時計・肖像画・最後に現れた血の手形・鏡・ノックの出どころ）。
        guideTarget =
            requiredAnomaly == Stage2Anomaly::FalseDoor ? FalseDoorTarget :
            requiredAnomaly == Stage2Anomaly::Clock ? ClockTarget :
            requiredAnomaly == Stage2Anomaly::Portrait ? PortraitTarget :
            requiredAnomaly == Stage2Anomaly::Handprint ? m_HandprintAnomaly.GetLatestPosition() :
            requiredAnomaly == Stage2Anomaly::Mirror
                ? Vector3(MirrorAnomaly::SurfaceX, MirrorAnomaly::CenterY, MirrorAnomaly::CenterZ) :
            requiredAnomaly == Stage2Anomaly::Puddle
                ? Vector3(PuddleReflectionAnomaly::PuddleCenterX, PuddleReflectionAnomaly::FloorY,
                    PuddleReflectionAnomaly::PuddleCenterZ) :
            GetKnockListenPoint();
    }
    else if (confirmationPending)
    {
        guideTarget = ConfirmationPanelTarget;
    }
    else if (m_LoopCount >= Stage2FinalLoopCount && !m_SignalPuzzle.IsComplete())
    {
        if (m_SignalPuzzle.GetStep() == 0)
        {
            guideTarget = BlueSignalTarget;
        }
        else if (m_SignalPuzzle.GetStep() == 1)
        {
            guideTarget = AmberSignalTarget;
        }
        else
        {
            guideTarget = RedSignalTarget;
        }
    }
    return guideTarget;
}

// 始まりの暗転・章のカード・周回のカード・周回が変わった瞬間のまばたき
void Stage2Scene::DrawIntroAndLoopCards()
{
    // 始まりの0.65秒は、黒からだんだん明るくしている
    if (m_VisualTimer < Hud::IntroFadeSeconds)
    {
        const float fade = 1.0f - m_VisualTimer / Hud::IntroFadeSeconds;
        m_Hud.DrawBlink(fade * fade);
    }
    // 始まりの4.2秒は章のカードを、周回が変わったときは周回のカードを出している
    if (m_VisualTimer < Hud::ChapterCardSeconds)
    {
        m_Hud.DrawChapterCard(
            "2階",
            "廊下の変化を見逃さない",
            m_VisualTimer);
    }
    else if (m_LoopTransitionTimer >= 0.0f)
    {
        constexpr std::string_view cycleTitles[] =
        {
            "1回目を通過",
            "2回目を通過",
            "3回目を通過"
        };
        constexpr std::string_view cycleSubtitles[] =
        {
            "同じ廊下へ戻ってきた",
            "何かが移動している",
            "信号復旧を開始する"
        };
        static_assert(std::size(cycleTitles) == Stage2FinalLoopCount);
        static_assert(std::size(cycleSubtitles) == std::size(cycleTitles));
        const size_t cycleIndex = static_cast<size_t>((std::clamp)(
            m_LoopCount - 1, 0, Stage2FinalLoopCount - 1));
        m_Hud.DrawChapterCard(
            cycleTitles[cycleIndex],
            cycleSubtitles[cycleIndex],
            m_LoopTransitionTimer);
    }
    // 周回が変わった瞬間のまばたき
    if (m_LoopBlinkTimer > 0.0f)
    {
        const float blinkRate =
            (std::clamp)(m_LoopBlinkTimer / Stage2LoopBlinkSeconds, 0.0f, 1.0f);
        m_Hud.DrawBlink(blinkRate * blinkRate * LoopBlinkDarkness);
    }
}

// 捕まったときと、脱出の演出の後半で、画面を暗くしている
void Stage2Scene::DrawScreenFades()
{
    ExitTrigger* exit = m_Objects.exit;
    // 捕まったときは画面を暗くしている
    if (m_CaughtSequence.IsActive())
    {
        m_Hud.DrawDeathStatic(
            m_CaughtSequence.GetDeathNoiseStrength(),
            m_CaughtSequence.ShowDeathText());
        const float caughtFade = m_CaughtSequence.GetFadeRate();
        m_Hud.DrawBlink(caughtFade * Hud::CaughtDarkness);
    }

    // 脱出の演出の後半で、画面をなめらかに暗くしている
    if (exit != nullptr && exit->IsEscaping())
    {
        const float fadeRate = (std::clamp)(
            (exit->GetEscapeProgress() - EscapeFadeStart) / EscapeFadeRange,
            0.0f, 1.0f);
        const float smoothFade =
            MathUtility::SmoothCurve(fadeRate);
        m_Hud.DrawBlink(smoothFade * EscapeDarkness);
    }
}

// 目的表示の文章を選ぶための状態を、各仕組みから読み取って集めている。
Stage2ObjectiveInput Stage2Scene::MakeObjectiveInput(bool confirmationPending) const
{
    Stage2ObjectiveInput input;
    input.layoutNotice = m_LayoutNoticeTimer > 0.0f ? std::string_view(m_LayoutNotice) : std::string_view{};
    input.loopCount = m_LoopCount;
    input.progressHintSeconds = m_ProgressHintTimer;
    input.controllerConnected = Input::IsControllerConnected();

    input.finalDoorOpen = m_Objects.door != nullptr && m_Objects.door->IsOpen();
    input.escaping = m_Objects.exit != nullptr && m_Objects.exit->IsEscaping();
    input.finalDoorReady = m_FinalDoorReady;
    input.confirmationPending = confirmationPending;
    input.confirmationHandledThisLoop = m_ConfirmationHandledThisLoop;

    input.requiredAnomaly = m_AnomalyPlan.GetRequired(m_LoopCount);
    input.requiredAnomalyFound = IsRequiredAnomalyFound();
    input.falseDoorObserved = m_FalseDoorAnomaly.WasObserved();
    input.portraitStaring = m_PortraitAnomaly.IsStaring();
    input.handprintFollowing = m_HandprintAnomaly.IsFollowing();
    input.mirrorWaitingForTurn = m_MirrorAnomaly.IsWaitingForTurn();
    input.puddleWaitingForLookUp = m_PuddleAnomaly.IsWaitingForLookUp();
    input.hiding = m_Objects.player != nullptr && m_Objects.player->IsHiding();
    input.hidingNotice = m_Notices.hiding > 0.0f;
    input.knockListening = m_KnockingAnomaly.IsListening();
    input.unseenNear = m_Objects.player != nullptr && m_UnseenPresence.IsNear(m_Objects.player->GetPosition());

    input.signalPuzzleComplete = m_SignalPuzzle.IsComplete();
    input.signalPuzzleStep = m_SignalPuzzle.GetStep();
    input.puzzleFeedbackVisible = m_PuzzleFeedback.IsVisible();
    input.puzzleFeedbackType = m_PuzzleFeedback.GetType();
    input.puzzleMistakeCount = m_PuzzleFeedback.GetMistakeCount();

    input.caught = m_CaughtSequence.IsActive();
    input.presenceTooClose = m_QuietRecovery.tooClose;
    input.quietRecoverySucceeded = m_QuietRecovery.successNotice > 0.0f;
    input.quietRecoveryInProgress = m_QuietRecovery.progress > 0.0f;
    input.noiseShadowActive =
        m_Objects.noiseShadow != nullptr && m_Objects.noiseShadow->IsActive();
    input.finalGazePenalty = m_FinalSequence.HasGazePenalty();
    input.finalSequenceActive = m_FinalSequence.IsSequenceActive();
    input.finalPursuitActive = m_FinalSequence.IsPursuitActive();
    input.finalSequenceArmed = m_FinalSequenceArmed;

    input.observedScareNotice = m_ObservedScareSequence.GetNoticeTimer() > 0.0f;
    input.chargerNotice = m_Notices.charger > 0.0f;
    input.evidenceNotice = m_Notices.evidence > 0.0f;
    input.signalNotice = m_Notices.signal > 0.0f;
    input.stalkerNotice = m_NoiseThreatSystem.GetStalkerNoticeTimer() > 0.0f;
    input.wetStepNotice = m_NoiseThreatSystem.GetWetStepNoticeTimer() > 0.0f;
    input.noiseWarning = m_NoiseThreatSystem.GetWarningTimer() > 0.0f;
    input.scratchNotice = m_ScratchAnomaly.GetNoticeTimer() > 0.0f;
    input.falseDoorNotice = m_FalseDoorAnomaly.GetNoticeTimer() > 0.0f;
    input.clockNotice = m_ClockAnomaly.GetNoticeTimer() > 0.0f;
    input.portraitNotice = m_PortraitAnomaly.GetNoticeTimer() > 0.0f;
    input.handprintNotice = m_HandprintAnomaly.GetNoticeTimer() > 0.0f;
    input.mirrorNotice = m_MirrorAnomaly.GetNoticeTimer() > 0.0f;
    input.puddleNotice = m_PuddleAnomaly.GetNoticeTimer() > 0.0f;
    input.knockNotice = m_KnockingAnomaly.GetNoticeTimer() > 0.0f;
    input.unseenNotice = m_UnseenPresence.GetNoticeTimer() > 0.0f;
    input.loopNotice = m_Notices.loop > 0.0f;
    return input;
}
