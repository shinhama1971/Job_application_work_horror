// ============================================================================
// ファイルの役割: 1面のHUD（目的・目的地の方向・章のカード・暗転・暗証番号の入力・ポーズ）と、監視映像の描画を担当している。
// 主な技術: 状態に応じたUIの重ね方、描く順番の制御、目的表示の選択を別の関数に任せる設計
// ============================================================================

#include "StageScene.h"
#include "Stage1FuseProgress.h"

namespace
{
    // 目的地の方向の先：出口の送電盤、主電源の配電盤の位置
    const DirectX::SimpleMath::Vector3 ExitPowerPanelTarget(145.0f, -90.0f, 270.0f);
    const DirectX::SimpleMath::Vector3 FuseBoxTarget(-180.0f, -90.0f, 35.0f);
    // 最後のドアを指すときの高さ（ドアの中心）
    constexpr float EndDoorTargetY = -74.0f;
    // 主電源を戻すのに要るヒューズの数
    constexpr int RequiredFuseCount = Core::GameState::RequiredFuseCount;
}
#include "MathUtility.h"
#include "Game.h"
#include "Input.h"

#include "Player.h"
#include "Ground.h"
#include "Wall.h"
#include "Item.h"
#include "Door.h"
#include "FuseBox.h"
#include "CeilingLight.h"
#include "ExitTrigger.h"
#include "BatteryItem.h"
#include "ScreenDustOverlay.h"
#include "ScareTrigger.h"
#include "ShadowMan.h"
#include "KeyItem.h"
#include "SceneLayoutBuilder.h"
#include <SimpleMath.h>
#include <algorithm>
#include <cmath>
#include <string>

using namespace DirectX::SimpleMath;

void StageScene::RenderOffscreen()
{
    // 監視映像を見ている間だけ、選んだカメラの視点を本描画の前に描いている。
    m_Surveillance.RenderFeeds();
}

// 1面のHUDを、下から順に重ねて描いている
void StageScene::Draw(Camera* camera)
{
    Core::Game* game = Core::Game::GetInstance();
    Player* player = m_Objects.player;

    if (player == nullptr)
    {
        return;
    }

    DrawLayoutEditor(camera);

    // 監視映像を見ている間は、映像の画面（とポーズ）だけを描いている
    if (m_Surveillance.IsViewing())
    {
        m_Surveillance.DrawFeed(m_Hud);
        DrawPauseMenu();
        return;
    }

    FuseBox* exitPowerPanel = m_Objects.exitPowerPanel;
    const bool exitPowerActivated =
        exitPowerPanel != nullptr && exitPowerPanel->IsActivated();

    const int fuseCount = game->GetItemCount();
    ExitTrigger* exitTrigger = m_Objects.exitTrigger;
    // どの目的・知らせ・ヒントを出すかの優先順位は、SelectStage1Objectiveにまとめている。
    const std::string objectiveText = SelectStage1Objective(MakeObjectiveInput());

    // 右上の電波は、心拍と同じ影の近さで本数を減らしている。死亡演出の間は0本（圏外）まで落としている
    const bool deathActive = m_Death.IsActive() || m_Surveillance.IsCaughtActive();
    // 復帰した直後も、余韻が残っている間は電波の戻りを遅らせている（審査会対応：怖さの追加）
    const float recoveryBlend = m_DeathRecoveryGlow / DeathRecoveryGlowSeconds;
    m_Hud.SetSignalThreat(deathActive ? 1.0f : (std::max)(ComputeThreatRate(*player), recoveryBlend));
    // 目的表示なしの設定では、何をすべきかを説明しない静かな画面にしている。
    m_Hud.Draw(
        *player,
        fuseCount,
        m_InteractionSystem.GetPrompt(),
        game->IsGuideEnabled() ? std::string_view(objectiveText) : std::string_view{});

    // 録音と無線の字幕（目的表示なしの設定でも出す。物語の一部で、操作の説明ではないため）。
    // 赤い濁流が押し寄せている間は、見せ場の波を字幕で隠さないよう出さない（水に呑まれて電波が途切れたように見せる）
    if (!m_CorridorFlood.IsActive())
    {
        Hud::RadioView radioView;
        m_Transmissions.FillView(radioView);
        m_Hud.DrawRadio(radioView);
    }

    // 目的地の方向：始まりの4.2秒の後、進み具合に合わせて次に行く場所を指している（普段はループ廊下の突き当たりの最後のドア）
    if (game->IsGuideEnabled() &&
        m_StageVisualTimer >= Hud::ChapterCardSeconds &&
        (exitTrigger == nullptr || !exitTrigger->IsEscaping()))
    {
        m_Hud.DrawObjectiveGuide(
            *camera,
            player->GetPosition(),
            SelectGuideTarget(fuseCount, exitPowerActivated));
    }

    DrawScreenFades();
    // 暗証番号の入力画面を開いていれば描いている
    m_KeypadDoor.Draw(m_Hud);

    DrawPauseMenu();
}

// Debug版だけ（ENABLE_LAYOUT_EDITOR。配布する Release の exe ではファイルを書き換えないよう外している）：デバッグ画面（F1）の配置エディタで小物を選んで動かし、Save で配置のファイルへ書き戻している。
// 書き戻したら読み直して、ファイルの行番号を新しくしている。
void StageScene::DrawLayoutEditor(Camera* camera)
{
#if defined(ENABLE_IMGUI) && defined(ENABLE_LAYOUT_EDITOR)
    Core::Game* game = Core::Game::GetInstance();
    if (camera != nullptr)
    {
        SceneLayoutBuilder builder(*game, m_Objects.objectNames);
        switch (m_PropLayoutEditor.Draw(builder, m_Objects.layoutProps, *camera))
        {
        case PropLayoutEditor::Action::Saved:
            if (ReloadPropLayout())
            {
                m_LayoutNotice = "配置のファイルに書き戻した";
            }
            break;
        case PropLayoutEditor::Action::SaveFailed:
            m_LayoutNotice = m_PropLayoutEditor.GetError();
            m_LayoutNoticeTimer = PropLayoutFile::LayoutErrorNoticeSeconds;
            break;
        case PropLayoutEditor::Action::ReloadFile:
            ReloadPropLayout();
            break;
        case PropLayoutEditor::Action::None:
            break;
        }
    }
#else
    (void)camera;
#endif
}

// ポーズ中はポーズメニューを重ねている（1階として表示）
void StageScene::DrawPauseMenu()
{
    Core::Game* game = Core::Game::GetInstance();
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
            1,
            game->GetRunTimeSeconds(),
            game->GetCaughtCount());
    }
}

// 目的地の方向：進み具合に合わせて次に行く場所を選んでいる（普段はループ廊下の突き当たりの最後のドア）
Vector3 StageScene::SelectGuideTarget(int fuseCount, bool exitPowerActivated)
{
    Core::Game* game = Core::Game::GetInstance();
    const Vector3 endDoorTarget(Stage1EndDoorX, EndDoorTargetY, Stage1EndDoorZ);
    Vector3 guideTarget = endDoorTarget;
    if (m_HiddenRoom.IsTrapped() && m_Objects.hiddenRoom.key != nullptr)
    {
        // 隠し部屋に閉じ込められている間は、鍵の場所を指している。
        guideTarget = m_Objects.hiddenRoom.key->GetPosition();
    }
    // 電力が戻った後は、出口の送電盤、次に最後のドアを指している
    else if (game->IsPowerRestored() && !exitPowerActivated)
    {
        guideTarget = ExitPowerPanelTarget;
    }
    else if (game->IsPowerRestored())
    {
        guideTarget = endDoorTarget;
    }
    // ヒューズの位置はプレイごとに変わるため、配置したObjectから読んでいる。
    else if (fuseCount <= 0 && m_Objects.firstFuse != nullptr)
    {
        guideTarget = m_Objects.firstFuse->GetPosition();
    }
    else if (fuseCount == 1 && m_CorridorLoopCount >= 1 && m_Objects.secondFuse != nullptr)
    {
        guideTarget = m_Objects.secondFuse->GetPosition();
    }
    else if (fuseCount == Stage1FuseProgress::BeforeLastFuse &&
        m_CorridorLoopCount >= Stage1FuseProgress::LoopsToUnlockLastFuse)
    {
        // 3本目：西棟の鍵をまだ拾っていなくて、暗証番号の扉が開いていれば、その部屋の奥のヒューズを指している
        if (m_WestWing.GetStep() == Stage1WestWing::Step::FindKey && m_KeypadDoor.IsSolved() &&
            m_Objects.keypadRoomFuse != nullptr && m_Objects.keypadRoomFuse->IsActive())
        {
            guideTarget = m_Objects.keypadRoomFuse->GetPosition();
        }
        else
        {
            // 3本目は西棟の奥。鍵 → 西側の扉 → 一番近い排水バルブ → ヒューズの順に指している。
            guideTarget = m_WestWing.GetGuideTarget();
        }
    }
    // ヒューズが3本そろったら、配電盤を指している
    else if (fuseCount >= RequiredFuseCount)
    {
        guideTarget = FuseBoxTarget;
    }
    return guideTarget;
}

// 始まりの暗転と章のカード、捕まったときと階段を上るときの暗転
void StageScene::DrawScreenFades()
{
    // ループ廊下の水に追いつかれたときは、真っ暗にしてから開始地点で明るくしている
    if (const float floodBlackout = m_CorridorFlood.GetBlackout(); floodBlackout > 0.0f)
    {
        m_Hud.DrawBlink(floodBlackout, 1.0f);
    }
    // 始まりの0.65秒は黒からだんだん明るくし、4.2秒までは章のカードを出している
    if (m_StageVisualTimer < Hud::IntroFadeSeconds)
    {
        const float fade = 1.0f - m_StageVisualTimer / Hud::IntroFadeSeconds;
        m_Hud.DrawBlink(fade * fade);
    }
    if (m_StageVisualTimer < Hud::ChapterCardSeconds)
    {
        m_Hud.DrawChapterCard(
            "1階", "ヒューズを集めて電力を復旧する", m_StageVisualTimer);
    }
    // 監視カメラの確認で捕まったときは、ノイズを重ねてから画面を暗くしている
    if (m_Surveillance.IsCaughtActive())
    {
        m_Hud.DrawDeathStatic(m_Surveillance.GetCaughtNoiseStrength(), m_Surveillance.ShowCaughtDeathText());
        m_Hud.DrawBlink(m_Surveillance.GetCaughtFadeRate() * Hud::CaughtDarkness);
    }
    // 天井裏の足音・廊下の濁流・書類保管室の影に捕まったとき（死亡演出）も、同じくノイズを重ねてから画面を暗くしている
    if (m_Death.IsActive())
    {
        m_Hud.DrawDeathStatic(m_Death.GetDeathNoiseStrength(), m_Death.ShowDeathText());
        m_Hud.DrawBlink(m_Death.GetFadeRate() * Hud::CaughtDarkness);
    }
    else if (m_DeathRecoveryGlow > 0.0f)
    {
        // 復帰した直後も、電波障害の余韻だけを少し残している（画面は暗くしない）
        const float glowRate = m_DeathRecoveryGlow / DeathRecoveryGlowSeconds;
        m_Hud.DrawDeathStatic(glowRate * DeathRecoveryGlowPeakNoise, false);
    }
    // 最後のドアの先の階段を上っている間は、上の段へ近づくにつれて画面をなめらかに暗くし、上り切る頃に真っ暗にしている（2面へ続く）
    if (m_Objects.exitTrigger != nullptr && m_Objects.exitTrigger->IsEscaping() && m_Objects.exitTrigger->IsStairClimb())
    {
        constexpr float StairClimbFadeStartProgress = 0.55f;
        constexpr float StairClimbFadeProgressSpan = 0.45f;
        const float fadeRate = (std::clamp)((m_Objects.exitTrigger->GetEscapeProgress() - StairClimbFadeStartProgress) /
            StairClimbFadeProgressSpan, 0.0f, 1.0f);
        m_Hud.DrawBlink(MathUtility::SmoothCurve(fadeRate), 1.0f);
    }
}

// 目的表示の文章を選ぶための状態を、各仕組みから読み取って集めている。
Stage1ObjectiveInput StageScene::MakeObjectiveInput() const
{
    const Core::Game* game = Core::Game::GetInstance();
    Stage1ObjectiveInput input;
    input.fuseCount = game->GetItemCount();
    input.corridorLoopCount = m_CorridorLoopCount;
    input.progressHintSeconds = m_ProgressHintTimer;

    input.powerRestored = game->IsPowerRestored();
    input.powerRestoreActive = m_PowerSequence.IsRestoreActive();
    input.powerRestoreSeconds = m_PowerSequence.GetRestoreTimer();
    input.exitPowerActivated =
        m_Objects.exitPowerPanel != nullptr && m_Objects.exitPowerPanel->IsActivated();
    input.exitPowerReady = m_PowerSequence.IsExitComplete();
    input.exitDoorOpen = m_Objects.exitDoor != nullptr && m_Objects.exitDoor->IsOpen();
    input.escaping =
        m_Objects.exitTrigger != nullptr && m_Objects.exitTrigger->IsEscaping();

    if (m_Objects.player != nullptr)
    {
        m_Surveillance.FillObjectiveInput(input, *m_Objects.player);
    }

    input.fuseWatcherState = m_FuseWatcherState;
    input.storageScarePhase = m_StorageScarePhase;
    input.exitOmenSeconds = m_ExitOmenSequence.GetTimer();
    input.scareLightNoticeSeconds = m_ScareLightSequence.GetNoticeTimer();

    input.chargerNotice = m_ChargerNoticeTimer > 0.0f;
    input.evidenceNotice = m_EvidenceNoticeTimer > 0.0f;
    input.storageScareNotice = m_StorageScareNoticeTimer > 0.0f;
    input.fuseNotice = m_FuseNoticeTimer > 0.0f;
    input.fuseWatcherNotice = m_FuseWatcherNoticeTimer > 0.0f;
    input.loopNotice = m_LoopNoticeTimer > 0.0f;
    input.hiddenRoomText = m_HiddenRoom.GetObjectiveText();
    input.archiveStalkerText = m_ArchiveStalkerNoticeTimer > 0.0f
        ? m_ArchiveStalkerNotice
        : std::string_view{};
    input.westWingStep = static_cast<int>(m_WestWing.GetStep());
    input.westWingValvesOpened = m_WestWing.GetOpenedValveCount();
    input.westWingText = m_WestWing.GetObjectiveText();
    input.keypadSolved = m_KeypadDoor.IsSolved();
    input.keypadFuseReturned = m_KeypadFuseReturned;
    input.emptyFuseCaseNotice = m_EmptyFuseCaseNoticeTimer > 0.0f;
    // 暗証番号の部屋で3本目を取った後は、西棟の知らせ（水が引いた、ヒューズを探す など）を出さない
    if (m_Objects.keypadRoomFuse != nullptr && m_Objects.keypadRoomFuse->IsCollected())
    {
        input.westWingText = std::string_view{};
    }
    input.safeLightText = m_SafeLights.GetNoticeText();
    input.layoutNotice = m_LayoutNoticeTimer > 0.0f ? std::string_view(m_LayoutNotice) : std::string_view{};
    return input;
}
