// ============================================================================
// ファイルの役割: 目的・操作のヒント・電池の残りなど、ゲーム画面に重ねるUI（HUD）を描いている。
// 主な技術: 四角形を並べた2D描画、画面の端を基準にした配置、状態に応じた表示
// ============================================================================

#include "Hud.h"
#include "CaptureMode.h"
#include "HudText.h"

#include <algorithm>
#include <string>

#include "Application.h"
#include "Game.h"
#include "Input.h"
#include "Player.h"
#include "Renderer.h"

using namespace DirectX::SimpleMath;
using HudText::CountDisplayedCharacters;

namespace
{
    // --- 遊んでいる間の HUD の並べ方（キャンバスの単位。キャンバスは高さ864）
    // 画面の左・右・上の余白、右上の知らせの枠の内側の余白
    constexpr float LeftMargin = 34.0f;
    constexpr float RightMargin = 52.0f;
    constexpr float TopMargin = 28.0f;
    constexpr float NoticePadding = 14.0f;
    // 左下のゲージの枠の幅と、名前の文字を置く x
    constexpr float GaugePanelWidth = 230.0f;
    constexpr float GaugeLabelX = 43.0f;
    // ヒューズの数（左下の3つの四角）
    constexpr int FuseSlotCount = Core::GameState::RequiredFuseCount;
    // 電池とスタミナの最大値（%）と、色を変える割合（電池：半分以下で黄、2割以下で赤。スタミナ：4割以下で黄、2割以下で赤）
    constexpr float GaugeMaximum = 100.0f;
    constexpr float BatteryWarningRate = 0.5f;
    constexpr float BatteryDangerRate = 0.2f;
    constexpr float StaminaWarningRate = 0.40f;
    constexpr float StaminaDangerRate = 0.20f;
    // 右上に「電池残量が少ない」と出す残量（%）
    constexpr float LowBatteryNoticePercent = 20.0f;
    // 背景と通常の文字色は複数の表示で共通にし、ヒューズとゲージの色を揃える。
    namespace HudPalette
    {
        const Color Text = Color(0.88f, 0.92f, 0.90f, 0.85f);
        const Color Panel = Color(0.015f, 0.02f, 0.02f, 0.72f);
        const Color Inactive = Color(0.16f, 0.19f, 0.18f, 0.85f);
    }

    // 操作できるときだけ十字を広げ、操作できない対象は赤で知らせる。
    namespace ReticleLayout
    {
        constexpr float TargetExtent = 11.0f;
        constexpr float CenterGap = 2.0f;
        constexpr float StrokeWidth = 2.0f;
        constexpr float IdleExtent = 9.0f;
        const Color LockedColor = Color(0.92f, 0.28f, 0.20f, 0.96f);
        const Color TargetColor = Color(0.62f, 0.92f, 0.70f, 0.98f);
    }

    // 左上に目的を置き、必要な幅だけ文字の後ろを暗くする。
    namespace ObjectiveLayout
    {
        constexpr float TextPixelSize = 3.0f;
        constexpr float CharacterWidth = 18.0f;
        constexpr float PanelExtraWidth = 24.0f;
        constexpr float PanelHeight = 39.0f;
        constexpr float AccentWidth = 4.0f;
        constexpr float TextX = 48.0f;
        constexpr float TextY = 37.0f;
        const Color SafeColor = Color(0.52f, 0.92f, 0.58f, 0.95f);
        const Color DefaultColor = Color(0.88f, 0.82f, 0.62f, 0.95f);
    }

    // 記録と電池の知らせの高さ、文字サイズ、上下の間隔を揃える。
    namespace TopRightNoticeLayout
    {
        constexpr float EvidencePanelY = 74.0f;
        constexpr float EvidenceTextY = 82.0f;
        constexpr float PanelHeight = 34.0f;
        constexpr float TextPixelSize = 2.0f;
        const Color EvidenceCompleteColor = Color(0.92f, 0.78f, 0.34f, 0.96f);
        const Color EvidenceProgressColor = Color(0.62f, 0.78f, 0.70f, 0.88f);
    }

    // ヒューズ：左下の枠に「ヒューズ」の文字・ヒューズの形3つ・「1/3」の数を並べ、持っている分だけ明るくする。
    // （前は小さな四角3つだけで、何の数か分からないと審査会で言われた）
    namespace FuseLayout
    {
        // 枠（電池のゲージの枠と同じ幅）
        constexpr float PanelBottomOffset = 112.0f;
        constexpr float PanelHeight = 36.0f;
        // 「ヒューズ」の文字の高さ（下の端から）
        constexpr float LabelBottomOffset = 99.0f;
        // ヒューズの形：1つ目の x（ゲージの棒の始まりと揃える）、並べる間隔、上の端（下の端から）、大きさの倍率
        constexpr float FirstSlotX = 104.0f;
        constexpr float SlotSpacing = 36.0f;
        constexpr float SlotBottomOffset = 101.5f;
        constexpr float SlotScale = 1.25f;
        // 「1/3」の数：x、高さ（下の端から）、文字の大きさ
        constexpr float CountX = 214.0f;
        constexpr float CountBottomOffset = 101.0f;
        constexpr float CountPixelSize = 2.0f;
        // ヒューズの形の元の大きさ（倍率1のとき。口金の幅・ガラスの筒の高さと上の余白・中の線の高さと上の余白）
        constexpr float IconWidth = 24.0f;
        constexpr float IconHeight = 12.0f;
        constexpr float CapWidth = 5.0f;
        constexpr float GlassInset = 2.0f;
        constexpr float GlassHeight = 8.0f;
        constexpr float WireInset = 5.0f;
        constexpr float WireHeight = 2.0f;
        // 口金の継ぎ目（口金の内側に入れる暗い線）の x と幅
        constexpr float CapSeamX = 3.0f;
        constexpr float CapSeamWidth = 1.0f;
        // 色：真鍮の口金、ガラス、中の光る線、継ぎ目、持っていない印の影、全部そろったときの数の色
        const Color CapColor = Color(0.86f, 0.68f, 0.34f, 0.98f);
        const Color GlassColor = Color(0.52f, 0.78f, 0.70f, 0.62f);
        const Color WireColor = Color(0.98f, 0.94f, 0.72f, 1.0f);
        const Color SeamColor = Color(0.38f, 0.27f, 0.12f, 0.95f);
        const Color EmptyColor = Color(0.16f, 0.19f, 0.18f, 0.85f);
        const Color EmptyGlassColor = Color(0.08f, 0.10f, 0.10f, 0.85f);
        const Color CompleteColor = Color(0.92f, 0.78f, 0.34f, 0.96f);

        // 拾った瞬間の演出：真ん中に出る秒数、真ん中で止まって見せる終わり、左下へ着く時、着いた枠が光り終わる時（秒）
        constexpr float FlyAppearSeconds = 0.25f;
        constexpr float FlyHoldEndSeconds = 0.95f;
        constexpr float FlyArriveSeconds = 1.45f;
        constexpr float FlyEndSeconds = 1.8f;
        // 真ん中の位置（画面の高さに対する割合。下の文字が照準にかからない高さ）、大きさの倍率（出始め→止まっている間）
        constexpr float FlyCenterHeightRate = 0.34f;
        constexpr float FlyStartScale = 2.4f;
        constexpr float FlyScale = 4.0f;
        // 真ん中のヒューズの下に出す「ヒューズ 2/3」：ヒューズからの間、文字の大きさ、後ろの暗い帯の上下左右の余白
        constexpr float FlyTextGap = 18.0f;
        constexpr float FlyTextPixelSize = 3.0f;
        constexpr float FlyTextPadding = 10.0f;
        // 着いた枠を光らせる四角の余白と色
        constexpr float ArriveFlashPadding = 3.0f;
        const Color ArriveFlashColor = Color(0.98f, 0.92f, 0.62f, 0.85f);
    }

    // 電池とスタミナで横位置と文字の大きさを揃え、縦位置と高さを分ける。
    namespace GaugeLayout
    {
        constexpr float BatteryFillBottomOffset = 57.0f;
        constexpr float BatteryPanelBottomOffset = 66.0f;
        constexpr float BatteryLabelBottomOffset = 58.0f;
        constexpr float BatteryPanelHeight = 30.0f;
        constexpr float BatteryFillHeight = 12.0f;
        constexpr float StaminaPanelBottomOffset = 32.0f;
        constexpr float StaminaLabelBottomOffset = 26.0f;
        constexpr float StaminaFillBottomOffset = 25.0f;
        constexpr float StaminaPanelHeight = 24.0f;
        constexpr float StaminaFillHeight = 10.0f;
        constexpr float LabelPixelSize = 1.5f;
        constexpr float FillX = 104.0f;
        constexpr float FillWidth = 152.0f;
        const Color BatteryNormalColor = Color(0.42f, 0.82f, 0.48f, 0.95f);
        const Color StaminaNormalColor = Color(0.34f, 0.70f, 0.86f, 0.95f);
        const Color BatteryDangerColor = Color(0.92f, 0.18f, 0.12f, 0.95f);
        const Color BatteryWarningColor = Color(0.92f, 0.68f, 0.16f, 0.95f);
        const Color StaminaDangerColor = Color(0.90f, 0.25f, 0.16f, 0.95f);
        const Color StaminaWarningColor = Color(0.90f, 0.62f, 0.16f, 0.95f);
    }

    // 操作キーの枠を固定し、操作名の長さに合わせて全体の幅を広げる。
    namespace InteractionPromptLayout
    {
        constexpr float PanelExtraWidth = 88.0f;
        constexpr float PanelHeight = 58.0f;
        constexpr float PanelBottomOffset = 106.0f;
        constexpr float KeyPanelInset = 10.0f;
        constexpr float KeyPanelWidth = 44.0f;
        constexpr float KeyPanelHeight = 38.0f;
        constexpr float KeyGlyphX = 20.0f;
        constexpr float KeyGlyphY = 17.0f;
        constexpr float KeyGlyphSize = 24.0f;
        constexpr float TextX = 68.0f;
        constexpr float TextY = 22.0f;
        constexpr float TextPixelSize = 2.0f;
        const Color LockedTextColor = Color(0.85f, 0.22f, 0.18f, 0.95f);
    }

    // 電池の回復と残量警告を、記録の表示より上に置く。
    namespace BatteryNoticeLayout
    {
        constexpr float TextY = 36.0f;
        const Color RecoveryColor = Color(0.52f, 0.92f, 0.58f, 0.96f);
        const Color LowColor = Color(0.94f, 0.30f, 0.18f, 0.96f);
    }

    // 透明に近い暗転は四角形を描かずに済ませる。
    constexpr float BlinkDrawThreshold = 0.001f;

    // ボタンの印は小さくしても線がつぶれない太さに保つ。
    constexpr float KeyGlyphMinStroke = 2.0f;
    constexpr float KeyGlyphStrokeRatio = 0.18f;
    constexpr float KeyGlyphEMiddleWidthRatio = 0.82f;

}

// キャンバスの拡大率：描画解像度の高さ÷864
float Hud::GetCanvasScale()
{
    return (std::max)(static_cast<float>(Application::GetHeight()), 1.0f) / ReferenceHeight;
}

// キャンバスの幅：画面の縦横比に合わせて、864を基準にした幅にしている
float Hud::GetCanvasWidth()
{
    return static_cast<float>(Application::GetWidth()) / GetCanvasScale();
}

float Hud::GetCanvasHeight()
{
    return ReferenceHeight;
}

// HUD用のシェーダーと、最大の頂点数分のバッファを作っている（毎フレーム中身を書き換えて使っている）
void Hud::Init()
{
    m_Shader.CreateRequired("shader/hudVS.hlsl", "shader/hudPS.hlsl");
    std::vector<VERTEX_3D> initialVertices(MaxVertices);
    m_VertexBuffer.Create(initialVertices);
    m_Vertices.reserve(MaxVertices);
}

// テクスチャを四角形に貼り、ためている頂点とは別に、その場で描いている
void Hud::DrawTextureRectangle(
    ID3D11ShaderResourceView* texture,
    Shader& textureShader,
    float x,
    float y,
    float width,
    float height)
{
    if (texture == nullptr)
    {
        return;
    }

    const float right = x + width;
    const float bottom = y + height;
    const auto makeVertex = [](float px, float py, float u, float v)
    {
        VERTEX_3D vertex{};
        vertex.position = Vector3(px, py, 0.0f);
        vertex.color = Color(1.0f, 1.0f, 1.0f, 1.0f);
        vertex.uv = Vector2(u, v);
        return vertex;
    };

    m_Vertices.clear();
    m_Vertices.push_back(makeVertex(x, y, 0.0f, 0.0f));
    m_Vertices.push_back(makeVertex(right, y, 1.0f, 0.0f));
    m_Vertices.push_back(makeVertex(x, bottom, 0.0f, 1.0f));
    m_Vertices.push_back(makeVertex(x, bottom, 0.0f, 1.0f));
    m_Vertices.push_back(makeVertex(right, y, 1.0f, 0.0f));
    m_Vertices.push_back(makeVertex(right, bottom, 1.0f, 1.0f));
    // 前の頂点で今回の件数を描かないよう、転送できたときだけ描画する。
    if (!m_VertexBuffer.Modify(m_Vertices))
    {
        return;
    }

    // 座標はHUDのキャンバス単位なので、キャンバス全体が画面全体になる行列にしている。
    Renderer::SetWorldViewProjection2D(GetCanvasWidth(), GetCanvasHeight());
    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_NONE);
    Renderer::SetUV(0.0f, 0.0f, 1.0f, 1.0f);
    textureShader.SetGPU();
    m_VertexBuffer.SetGPU();

    ID3D11DeviceContext* context = Renderer::GetDeviceContext();
    context->PSSetShaderResources(0, 1, &texture);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(m_Vertices.size()), 0);

    // 使い終わったテクスチャを外している
    ID3D11ShaderResourceView* nullResource = nullptr;
    context->PSSetShaderResources(0, 1, &nullResource);
    Renderer::SetDepthEnable(true);
}

// 遊んでいる間のHUDを描いている。fuseCountが負なら、ヒューズの表示を出していない
void Hud::Draw(
    const Player& player,
    int fuseCount,
    std::string_view interactionPrompt,
    std::string_view objectiveText)
{
    // 撮影で画面の文字と表示を隠すとき（--no-hud）は描かない
    if (Tools::CaptureMode::HidesHud())
    {
        return;
    }
    m_Vertices.clear();

    // 調べる対象がある・開かない対象のときは、照準の色を緑・赤に変えている
    const bool hasInteractionTarget = !interactionPrompt.empty();
    const bool interactionLocked = hasInteractionTarget && (
        interactionPrompt.find("Requires") != std::string_view::npos ||
        interactionPrompt.find("no power") != std::string_view::npos ||
        interactionPrompt.find("Locked") != std::string_view::npos ||
        interactionPrompt.find("locked") != std::string_view::npos ||
        interactionPrompt.find("必要") != std::string_view::npos ||
        interactionPrompt.find("開かない") != std::string_view::npos);
    const Color reticleColor = interactionLocked
        ? ReticleLayout::LockedColor
        : (hasInteractionTarget
            ? ReticleLayout::TargetColor
            : HudPalette::Text);

    DrawObjective(objectiveText);
    DrawEvidenceCount();
    DrawReticle(hasInteractionTarget, reticleColor);
    DrawFuseSlots(fuseCount);
    DrawGauges(player);
    DrawInteractionPrompt(interactionPrompt, interactionLocked);
    DrawBatteryNotice(player);
    // 拾ったヒューズが飛ぶ演出は、ほかの表示の上に重ねる
    DrawFuseCollectFly(fuseCount);

    Flush();
}

void Hud::DrawObjective(std::string_view objectiveText)
{
    // 左上：今の目的。逃げる・電力が戻ったなどの安全な目的は緑、それ以外は黄色で出している
    if (!objectiveText.empty())
    {
        const float objectiveWidth =
            static_cast<float>(CountDisplayedCharacters(objectiveText)) *
            ObjectiveLayout::CharacterWidth + ObjectiveLayout::PanelExtraWidth;
        const bool isSafeObjective =
            objectiveText == "ESCAPE" ||
            objectiveText == "ESCAPED" ||
            objectiveText == "POWER RESTORED" ||
            objectiveText == "OPEN THE DOOR" ||
            objectiveText == "LEAVE";
        const Color objectiveColor = isSafeObjective
            ? ObjectiveLayout::SafeColor
            : ObjectiveLayout::DefaultColor;

        AddRectangle(LeftMargin, TopMargin, objectiveWidth, ObjectiveLayout::PanelHeight, HudPalette::Panel);
        AddRectangle(LeftMargin, TopMargin, ObjectiveLayout::AccentWidth, ObjectiveLayout::PanelHeight, objectiveColor);
        AddText(ObjectiveLayout::TextX, ObjectiveLayout::TextY, objectiveText, ObjectiveLayout::TextPixelSize, objectiveColor);
    }
}

void Hud::DrawEvidenceCount()
{
    const float screenWidth = GetCanvasWidth();

    // 任意で探せる情報（記録の数）は、必ず進める目的より控えめに表示し、両方を同時に分かるようにしている。
    // リザルト画面で数える探索の要素も、クリアする前から分かる表示にしている。
    Core::Game* game = Core::Game::GetInstance();
    const int evidenceCount = game != nullptr
        ? (std::clamp)(game->GetEvidenceCollected(), 0, Core::GameState::TotalEvidenceCount)
        : 0;
    const std::string evidenceText =
        "記録 " + std::to_string(evidenceCount) + " / " +
        std::to_string(Core::GameState::TotalEvidenceCount);
    const float evidenceWidth =
        static_cast<float>(CountDisplayedCharacters(evidenceText)) *
        TopRightNoticeLayout::TextPixelSize * GlyphAdvance;
    const float evidenceX = screenWidth - evidenceWidth - RightMargin;
    const Color evidenceColor = evidenceCount >= Core::GameState::TotalEvidenceCount
        ? TopRightNoticeLayout::EvidenceCompleteColor
        : TopRightNoticeLayout::EvidenceProgressColor;
    if (m_EvidenceVisible)
    {
        AddRectangle(evidenceX - NoticePadding, TopRightNoticeLayout::EvidencePanelY + m_TopRightOffset,
            evidenceWidth + NoticePadding * 2.0f, TopRightNoticeLayout::PanelHeight, HudPalette::Panel);
        AddText(evidenceX, TopRightNoticeLayout::EvidenceTextY + m_TopRightOffset,
            evidenceText, TopRightNoticeLayout::TextPixelSize, evidenceColor);
    }
}

void Hud::DrawReticle(bool hasInteractionTarget, const Color& reticleColor)
{
    const float screenWidth = GetCanvasWidth();
    const float screenHeight = GetCanvasHeight();

    // 視線の位置だけを伝える、小さな十字の照準を画面の中央に描いている。
    const float reticleExtent = hasInteractionTarget ? ReticleLayout::TargetExtent : ReticleLayout::IdleExtent;
    const float centerX = screenWidth * 0.5f;
    const float centerY = screenHeight * 0.5f;
    const float stroke = ReticleLayout::StrokeWidth;
    const float gap = ReticleLayout::CenterGap;
    const float armLength = reticleExtent - gap;
    AddRectangle(centerX - reticleExtent, centerY - stroke * 0.5f, armLength, stroke, reticleColor);
    AddRectangle(centerX + gap, centerY - stroke * 0.5f, armLength, stroke, reticleColor);
    AddRectangle(centerX - stroke * 0.5f, centerY - reticleExtent, stroke, armLength, reticleColor);
    AddRectangle(centerX - stroke * 0.5f, centerY + gap, stroke, armLength, reticleColor);
}

void Hud::DrawFuseSlots(int fuseCount)
{
    const float screenHeight = GetCanvasHeight();

    // 負の個数を「ヒューズの表示なし」として扱い、ヒューズのない面でも電池のHUDを共用している。
    if (fuseCount < 0)
    {
        m_ShownFuseCount = -1;
        m_FuseFlyTimer = -1.0f;
        return;
    }

    // 数が増えたら、拾ったヒューズが飛ぶ演出を始める（面の始めに初めて見た数は演出しない）
    const int clampedFuseCount = std::clamp(fuseCount, 0, FuseSlotCount);
    if (m_ShownFuseCount >= 0 && clampedFuseCount > m_ShownFuseCount)
    {
        m_FuseFlyTimer = 0.0f;
        m_FuseFlyIndex = clampedFuseCount - 1;
    }
    m_ShownFuseCount = clampedFuseCount;
    if (m_FuseFlyTimer >= 0.0f)
    {
        m_FuseFlyTimer += Application::GetDeltaTime();
        if (m_FuseFlyTimer >= FuseLayout::FlyEndSeconds)
        {
            m_FuseFlyTimer = -1.0f;
        }
    }
    // 飛んでいる途中のヒューズは、着くまで枠を空けておく
    const bool flying = m_FuseFlyTimer >= 0.0f && m_FuseFlyTimer < FuseLayout::FlyArriveSeconds;

    // 枠・「ヒューズ」の文字・ヒューズの形3つ・「1/3」の数（3本そろうと数を金色にする）
    AddRectangle(LeftMargin, screenHeight - FuseLayout::PanelBottomOffset, GaugePanelWidth, FuseLayout::PanelHeight, HudPalette::Panel);
    AddText(GaugeLabelX, screenHeight - FuseLayout::LabelBottomOffset,
        "ヒューズ", GaugeLayout::LabelPixelSize, HudPalette::Text);
    for (int i = 0; i < FuseSlotCount; ++i)
    {
        const float slotX = FuseLayout::FirstSlotX + static_cast<float>(i) * FuseLayout::SlotSpacing;
        const float slotY = screenHeight - FuseLayout::SlotBottomOffset;
        // 着いた直後は、枠を明るく光らせてから消している
        if (m_FuseFlyTimer >= FuseLayout::FlyArriveSeconds && i == m_FuseFlyIndex)
        {
            const float flash = 1.0f - (m_FuseFlyTimer - FuseLayout::FlyArriveSeconds) /
                (FuseLayout::FlyEndSeconds - FuseLayout::FlyArriveSeconds);
            Color flashColor = FuseLayout::ArriveFlashColor;
            flashColor.w *= std::clamp(flash, 0.0f, 1.0f);
            const float pad = FuseLayout::ArriveFlashPadding;
            AddRectangle(slotX - pad, slotY - pad,
                FuseLayout::IconWidth * FuseLayout::SlotScale + pad * 2.0f,
                FuseLayout::IconHeight * FuseLayout::SlotScale + pad * 2.0f, flashColor);
        }
        const bool collected = i < clampedFuseCount && !(flying && i == m_FuseFlyIndex);
        AddFuseIcon(slotX, slotY, FuseLayout::SlotScale, collected, 1.0f);
    }
    const int shownCount = flying ? clampedFuseCount - 1 : clampedFuseCount;
    AddText(FuseLayout::CountX, screenHeight - FuseLayout::CountBottomOffset,
        std::to_string(shownCount) + "/" + std::to_string(FuseSlotCount), FuseLayout::CountPixelSize,
        shownCount >= FuseSlotCount ? FuseLayout::CompleteColor : HudPalette::Text);
}

void Hud::DrawFuseCollectFly(int fuseCount)
{
    if (fuseCount < 0 || m_FuseFlyTimer < 0.0f || m_FuseFlyTimer >= FuseLayout::FlyArriveSeconds)
    {
        return;
    }
    const float screenWidth = GetCanvasWidth();
    const float screenHeight = GetCanvasHeight();
    const float t = m_FuseFlyTimer;

    // 真ん中の位置と、着く先（左下の枠のヒューズの真ん中）
    const Vector2 center(screenWidth * 0.5f, screenHeight * FuseLayout::FlyCenterHeightRate);
    const Vector2 target(
        FuseLayout::FirstSlotX + static_cast<float>(m_FuseFlyIndex) * FuseLayout::SlotSpacing +
            FuseLayout::IconWidth * FuseLayout::SlotScale * 0.5f,
        screenHeight - FuseLayout::SlotBottomOffset + FuseLayout::IconHeight * FuseLayout::SlotScale * 0.5f);

    // 出る（小さい所から大きく、薄い所から濃く）→ 止まって見せる → 加速しながら左下へ吸い込まれて小さくなる
    float scale = FuseLayout::FlyScale;
    float alpha = 1.0f;
    float textAlpha = 1.0f;
    Vector2 position = center;
    if (t < FuseLayout::FlyAppearSeconds)
    {
        const float appear = t / FuseLayout::FlyAppearSeconds;
        const float eased = appear * appear * (3.0f - 2.0f * appear);
        scale = FuseLayout::FlyStartScale + (FuseLayout::FlyScale - FuseLayout::FlyStartScale) * eased;
        alpha = appear;
        textAlpha = appear;
    }
    else if (t >= FuseLayout::FlyHoldEndSeconds)
    {
        const float move = (t - FuseLayout::FlyHoldEndSeconds) /
            (FuseLayout::FlyArriveSeconds - FuseLayout::FlyHoldEndSeconds);
        const float eased = move * move;
        position = Vector2::Lerp(center, target, eased);
        scale = FuseLayout::FlyScale + (FuseLayout::SlotScale - FuseLayout::FlyScale) * eased;
        textAlpha = std::clamp(1.0f - move * 2.0f, 0.0f, 1.0f);
    }

    const float iconWidth = FuseLayout::IconWidth * scale;
    const float iconHeight = FuseLayout::IconHeight * scale;
    AddFuseIcon(position.x - iconWidth * 0.5f, position.y - iconHeight * 0.5f, scale, true, alpha);

    // 「ヒューズ 2/3」（真ん中に止まっている間だけ。動き出したら消える）
    if (textAlpha > 0.0f)
    {
        const std::string text = "ヒューズ " + std::to_string(m_FuseFlyIndex + 1) + "/" + std::to_string(FuseSlotCount);
        const float textY = center.y + FuseLayout::IconHeight * FuseLayout::FlyScale * 0.5f + FuseLayout::FlyTextGap;
        const float textWidth = TextWidth(text, FuseLayout::FlyTextPixelSize);
        const float pad = FuseLayout::FlyTextPadding;
        Color panelColor = HudPalette::Panel;
        panelColor.w *= textAlpha;
        AddRectangle((screenWidth - textWidth) * 0.5f - pad, textY - pad,
            textWidth + pad * 2.0f, GlyphRows * FuseLayout::FlyTextPixelSize + pad * 2.0f, panelColor);
        Color textColor = m_FuseFlyIndex + 1 >= FuseSlotCount ? FuseLayout::CompleteColor : HudPalette::Text;
        textColor.w *= textAlpha;
        AddCenteredText(textY, text, FuseLayout::FlyTextPixelSize, textColor);
    }
}

void Hud::AddFuseIcon(float x, float y, float scale, bool collected, float alpha)
{
    // 色に全体の濃さを掛けている
    const auto fade = [alpha](Color color)
        {
            color.w *= alpha;
            return color;
        };
    const Color cap = fade(collected ? FuseLayout::CapColor : FuseLayout::EmptyColor);
    const Color glass = fade(collected ? FuseLayout::GlassColor : FuseLayout::EmptyGlassColor);
    const float capWidth = FuseLayout::CapWidth * scale;
    const float width = FuseLayout::IconWidth * scale;
    const float height = FuseLayout::IconHeight * scale;

    // ガラスの筒（両端の口金の間）
    AddRectangle(x + capWidth, y + FuseLayout::GlassInset * scale,
        width - capWidth * 2.0f, FuseLayout::GlassHeight * scale, glass);
    // 両端の真鍮の口金
    AddRectangle(x, y, capWidth, height, cap);
    AddRectangle(x + width - capWidth, y, capWidth, height, cap);
    if (!collected)
    {
        return;
    }
    // 中の光る線と、口金の継ぎ目
    AddRectangle(x + capWidth, y + FuseLayout::WireInset * scale,
        width - capWidth * 2.0f, FuseLayout::WireHeight * scale, fade(FuseLayout::WireColor));
    AddRectangle(x + FuseLayout::CapSeamX * scale, y, FuseLayout::CapSeamWidth * scale, height, fade(FuseLayout::SeamColor));
    AddRectangle(x + width - (FuseLayout::CapSeamX + FuseLayout::CapSeamWidth) * scale, y,
        FuseLayout::CapSeamWidth * scale, height, fade(FuseLayout::SeamColor));
}

void Hud::DrawGauges(const Player& player)
{
    const float screenHeight = GetCanvasHeight();

    // 懐中電灯の電池の枠と残りのゲージを描いている（50%以下で黄色、20%以下で赤）。
    const float batteryRate = std::clamp(
        player.GetBattery() / GaugeMaximum, 0.0f, 1.0f);
    Color batteryColor = GaugeLayout::BatteryNormalColor;
    if (batteryRate <= BatteryDangerRate)
    {
        batteryColor = GaugeLayout::BatteryDangerColor;
    }
    else if (batteryRate <= BatteryWarningRate)
    {
        batteryColor = GaugeLayout::BatteryWarningColor;
    }

    AddRectangle(LeftMargin, screenHeight - GaugeLayout::BatteryPanelBottomOffset, GaugePanelWidth, GaugeLayout::BatteryPanelHeight, HudPalette::Panel);
    AddText(GaugeLabelX, screenHeight - GaugeLayout::BatteryLabelBottomOffset,
        "ライト", GaugeLayout::LabelPixelSize, HudPalette::Text);
    AddRectangle(GaugeLayout::FillX, screenHeight - GaugeLayout::BatteryFillBottomOffset,
        GaugeLayout::FillWidth, GaugeLayout::BatteryFillHeight, HudPalette::Inactive);
    if (batteryRate > 0.0f)
    {
        AddRectangle(GaugeLayout::FillX, screenHeight - GaugeLayout::BatteryFillBottomOffset,
            GaugeLayout::FillWidth * batteryRate, GaugeLayout::BatteryFillHeight, batteryColor);
    }

    // スタミナのゲージの色（40%以下で黄色、20%以下で赤）
    const float staminaRate = std::clamp(
        player.GetStamina() / GaugeMaximum, 0.0f, 1.0f);
    Color staminaColor = GaugeLayout::StaminaNormalColor;
    if (staminaRate <= StaminaDangerRate)
    {
        staminaColor = GaugeLayout::StaminaDangerColor;
    }
    else if (staminaRate <= StaminaWarningRate)
    {
        staminaColor = GaugeLayout::StaminaWarningColor;
    }

    // 走れない間はスタミナを使わないため、ゲージ自体を出していない。
    if (player.IsSprintAllowed())
    {
        AddRectangle(LeftMargin, screenHeight - GaugeLayout::StaminaPanelBottomOffset, GaugePanelWidth, GaugeLayout::StaminaPanelHeight, HudPalette::Panel);
        AddText(GaugeLabelX, screenHeight - GaugeLayout::StaminaLabelBottomOffset,
            "スタミナ", GaugeLayout::LabelPixelSize, HudPalette::Text);
        AddRectangle(GaugeLayout::FillX, screenHeight - GaugeLayout::StaminaFillBottomOffset,
            GaugeLayout::FillWidth, GaugeLayout::StaminaFillHeight, HudPalette::Inactive);
        if (staminaRate > 0.0f)
        {
            AddRectangle(GaugeLayout::FillX, screenHeight - GaugeLayout::StaminaFillBottomOffset,
                GaugeLayout::FillWidth * staminaRate, GaugeLayout::StaminaFillHeight, staminaColor);
        }
    }
}

void Hud::DrawInteractionPrompt(std::string_view interactionPrompt, bool interactionLocked)
{
    const float screenWidth = GetCanvasWidth();
    const float screenHeight = GetCanvasHeight();

    // 押すキーと、実行される操作の名前を一緒に表示している。
    // ボタン名だけでは、拾う・開ける・脱出するのどれが起きるか分からなかったためである。
    if (!interactionPrompt.empty())
    {
        const Color promptColor = interactionLocked
            ? InteractionPromptLayout::LockedTextColor
            : HudPalette::Text;
        const float promptTextWidth =
            static_cast<float>(CountDisplayedCharacters(interactionPrompt)) *
            InteractionPromptLayout::TextPixelSize * GlyphAdvance;
        const float panelWidth = InteractionPromptLayout::PanelExtraWidth + promptTextWidth;
        const float panelHeight = InteractionPromptLayout::PanelHeight;
        const float panelX = (screenWidth - panelWidth) * 0.5f;
        const float panelY = screenHeight - InteractionPromptLayout::PanelBottomOffset;

        AddRectangle(panelX, panelY, panelWidth, panelHeight, HudPalette::Panel);
        AddRectangle(panelX + InteractionPromptLayout::KeyPanelInset, panelY + InteractionPromptLayout::KeyPanelInset,
            InteractionPromptLayout::KeyPanelWidth, InteractionPromptLayout::KeyPanelHeight, HudPalette::Inactive);
        // コントローラーがつながっていればA、なければEの印を出している
        if (Input::IsControllerConnected())
        {
            AddLetterA(panelX + InteractionPromptLayout::KeyGlyphX, panelY + InteractionPromptLayout::KeyGlyphY,
                InteractionPromptLayout::KeyGlyphSize, promptColor);
        }
        else
        {
            AddLetterE(panelX + InteractionPromptLayout::KeyGlyphX, panelY + InteractionPromptLayout::KeyGlyphY,
                InteractionPromptLayout::KeyGlyphSize, promptColor);
        }
        AddText(panelX + InteractionPromptLayout::TextX, panelY + InteractionPromptLayout::TextY,
            interactionPrompt, InteractionPromptLayout::TextPixelSize, promptColor);
    }
}

void Hud::DrawBatteryNotice(const Player& player)
{
    const float screenWidth = GetCanvasWidth();

    // 右上：電池を拾った直後は「回復した」、20%以下なら「残量が少ない」と出している
    std::string_view batteryNotice;
    Color batteryNoticeColor = BatteryNoticeLayout::RecoveryColor;
    if (player.GetBatteryNoticeTimer() > 0.0f)
    {
        batteryNotice = "電池を回復した";
    }
    else if (player.GetBattery() <= LowBatteryNoticePercent)
    {
        batteryNotice = "電池残量が少ない";
        batteryNoticeColor = BatteryNoticeLayout::LowColor;
    }
    if (!batteryNotice.empty())
    {
        const float noticeWidth =
            static_cast<float>(CountDisplayedCharacters(batteryNotice)) *
            TopRightNoticeLayout::TextPixelSize * GlyphAdvance;
        const float noticeX = screenWidth - noticeWidth - RightMargin;
        AddRectangle(noticeX - NoticePadding, TopMargin + m_TopRightOffset,
            noticeWidth + NoticePadding * 2.0f, TopRightNoticeLayout::PanelHeight, HudPalette::Panel);
        AddText(noticeX, BatteryNoticeLayout::TextY + m_TopRightOffset,
            batteryNotice, TopRightNoticeLayout::TextPixelSize, batteryNoticeColor);
    }
}


// 画面全体を黒で覆う。まばたきでは最大90%、玄関から入る暗転では完全に黒くする。
void Hud::DrawBlink(float opacity, float maximumOpacity)
{
    const float blinkOpacity = (std::clamp)(opacity, 0.0f, maximumOpacity);
    if (blinkOpacity <= BlinkDrawThreshold)
    {
        return;
    }

    m_Vertices.clear();
    AddRectangle(
        0.0f,
        0.0f,
        GetCanvasWidth(),
        GetCanvasHeight(),
        Color(0.0f, 0.0f, 0.0f, blinkOpacity));
    Flush();
}

// ためた頂点を捨てている
void Hud::Uninit()
{
    m_Vertices.clear();
}

// ためた頂点をGPUへ送り、アルファブレンドで1回で描いている
void Hud::Flush()
{
    if (m_Vertices.empty())
    {
        return;
    }

    // 前の頂点で今回の件数を描かないよう、転送できたときだけ描画する。
    if (!m_VertexBuffer.Modify(m_Vertices))
    {
        return;
    }

    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_ALPHABLEND);
    m_Shader.SetGPU();
    m_VertexBuffer.SetGPU();

    ID3D11DeviceContext* context = Renderer::GetDeviceContext();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->Draw(static_cast<UINT>(m_Vertices.size()), 0);

    Renderer::SetDepthEnable(true);
}

// 四角形を1つためている。キャンバス座標（左上が原点、下向きが+y）を、-1〜1の画面の座標に変換している
void Hud::AddRectangle(float x, float y, float width, float height, const Color& color)
{
    // 四角形1つ（三角形2枚）の頂点の数
    constexpr size_t QuadVertexCount = 6;
    if (m_Vertices.size() + QuadVertexCount > MaxVertices)
    {
        return;
    }

    const float screenWidth = GetCanvasWidth();
    const float screenHeight = GetCanvasHeight();

    const float left = x / screenWidth * 2.0f - 1.0f;
    const float right = (x + width) / screenWidth * 2.0f - 1.0f;
    const float top = 1.0f - y / screenHeight * 2.0f;
    const float bottom = 1.0f - (y + height) / screenHeight * 2.0f;

    const auto makeVertex = [&color](float px, float py)
    {
        VERTEX_3D vertex{};
        vertex.position = Vector3(px, py, 0.0f);
        vertex.color = color;
        return vertex;
    };

    m_Vertices.push_back(makeVertex(left, top));
    m_Vertices.push_back(makeVertex(right, top));
    m_Vertices.push_back(makeVertex(left, bottom));
    m_Vertices.push_back(makeVertex(left, bottom));
    m_Vertices.push_back(makeVertex(right, top));
    m_Vertices.push_back(makeVertex(right, bottom));
}

// 操作ボタンの印「E」を、縦線と3本の横線で組み立てている
void Hud::AddLetterE(float x, float y, float size, const Color& color)
{
    const float stroke = (std::max)(KeyGlyphMinStroke, size * KeyGlyphStrokeRatio);
    AddRectangle(x, y, stroke, size, color);
    AddRectangle(x, y, size, stroke, color);
    AddRectangle(x, y + size * 0.5f - stroke * 0.5f, size * KeyGlyphEMiddleWidthRatio, stroke, color);
    AddRectangle(x, y + size - stroke, size, stroke, color);
}

// 操作ボタンの印「A」を、左右の縦線と2本の横線で組み立てている（角ばった形）
void Hud::AddLetterA(float x, float y, float size, const Color& color)
{
    const float stroke = (std::max)(KeyGlyphMinStroke, size * KeyGlyphStrokeRatio);
    AddRectangle(x, y, stroke, size, color);
    AddRectangle(x + size - stroke, y, stroke, size, color);
    AddRectangle(x, y, size, stroke, color);
    AddRectangle(x, y + size * 0.5f - stroke * 0.5f, size, stroke, color);
}
