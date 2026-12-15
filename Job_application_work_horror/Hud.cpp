// ============================================================================
// ファイルの役割: 目的・操作のヒント・電池の残りなど、ゲーム画面に重ねるUI（HUD）を描いている。
// 主な技術: 四角形を並べた2D描画、画面の端を基準にした配置、状態に応じた表示、
//           無線機・計測器の画面に見せる四隅だけの枠と点滅する見出し、影の近さで減る電波の本数
// ============================================================================

#include "Hud.h"
#include "CaptureMode.h"
#include "HudText.h"

#include <algorithm>
#include <cmath>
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

    // 調査員の無線機・計測器の画面に見せる共通の見た目（12月13日。審査会で「UIをもっと凝ってほしい」と言われたため）。
    // 黒い四角の帯をやめ、薄い地に四隅だけの枠を描き、枠の上に小さな見出しを載せる。色は古い計測器の緑の蛍光色
    namespace TerminalStyle
    {
        // 枠の角の線の長さと太さ、見出しの文字の大きさと、枠の上の端からの高さ
        constexpr float CornerLength = 12.0f;
        constexpr float CornerThickness = 2.0f;
        constexpr float LegendPixelSize = 2.0f;
        constexpr float LegendRise = 18.0f;
        // 見出しの前で点滅する四角の大きさ・見出しとの間・点滅の周期（秒）
        constexpr float BlinkDotSize = 6.0f;
        constexpr float BlinkDotGap = 6.0f;
        constexpr float BlinkPeriod = 1.0f;
        const Color Fill = Color(0.010f, 0.024f, 0.018f, 0.58f);
        const Color Phosphor = Color(0.58f, 0.86f, 0.64f, 0.92f);
        const Color PhosphorDim = Color(0.40f, 0.62f, 0.46f, 0.72f);
        const Color Warning = Color(0.92f, 0.68f, 0.16f, 0.95f);
        const Color Danger = Color(0.92f, 0.24f, 0.16f, 0.95f);
    }

    // 照準：普段は小さな点だけ。調べられる物を見ると、点のまわりに四隅の枠が出る（緑。開かない物は赤）
    namespace ReticleLayout
    {
        constexpr float DotSize = 3.0f;
        constexpr float TargetHalfSize = 13.0f;
        constexpr float TargetCornerLength = 6.0f;
        constexpr float StrokeWidth = 2.0f;
        const Color IdleColor = Color(0.88f, 0.92f, 0.90f, 0.70f);
        const Color LockedColor = Color(0.92f, 0.28f, 0.20f, 0.96f);
        const Color TargetColor = Color(0.62f, 0.92f, 0.70f, 0.98f);
    }

    // 左上の目的：「受信中の指示」の見出しの下に、四隅の枠で囲んで出す（目的地の方向の欄がすぐ下にあるので、高さは前のまま）
    namespace ObjectiveLayout
    {
        constexpr float TextPixelSize = 3.0f;
        constexpr float CharacterWidth = 18.0f;
        constexpr float PanelExtraWidth = 24.0f;
        constexpr float PanelHeight = 39.0f;
        constexpr float TextX = 48.0f;
        constexpr float TextY = 37.0f;
        const Color SafeColor = Color(0.52f, 0.92f, 0.58f, 0.95f);
        const Color DefaultColor = Color(0.88f, 0.82f, 0.62f, 0.95f);
    }

    // 右上：電波の強さ（影が近いほど本数が減る）と、記録の数を1つの枠に並べる。電池の知らせはその上
    namespace TopRightNoticeLayout
    {
        constexpr float EvidencePanelY = 74.0f;
        constexpr float EvidenceTextY = 82.0f;
        constexpr float PanelHeight = 34.0f;
        constexpr float TextPixelSize = 2.0f;
        const Color EvidenceCompleteColor = Color(0.92f, 0.78f, 0.34f, 0.96f);
        const Color EvidenceProgressColor = Color(0.62f, 0.78f, 0.70f, 0.88f);
        // 電波の棒：本数、幅、間、一番低い棒の高さ、1本ごとに高くなる分、文字との間、記録との仕切りの幅
        constexpr int SignalBarCount = 4;
        constexpr float SignalBarWidth = 5.0f;
        constexpr float SignalBarGap = 3.0f;
        constexpr float SignalBarMinHeight = 5.0f;
        constexpr float SignalBarStep = 3.0f;
        constexpr float SignalLabelGap = 8.0f;
        constexpr float SectionGap = 22.0f;
        // 影の近さがこれを超えると、電波の本数が細かくちらつく。ちらつきの1コマの秒数
        constexpr float SignalFlickerThreat = 0.35f;
        constexpr float SignalFlickerSeconds = 0.12f;
        // 記録の印（カセットテープの形）：幅・高さ・線の太さ・リールの大きさと位置・文字との間
        constexpr float TapeWidth = 18.0f;
        constexpr float TapeHeight = 12.0f;
        constexpr float TapeStroke = 1.5f;
        constexpr float TapeReelSize = 3.0f;
        constexpr float TapeReelInset = 4.0f;
        constexpr float TapeGap = 8.0f;
    }

    // 左下の「調査員の端末」：ヒューズ・ライト・息を1つの枠に縦に並べる（ヒューズのない面と走れない間は、その行を出さない）
    namespace TerminalLayout
    {
        // 枠の左の x・幅、画面の下の端との間、上下の余白、1行の高さ
        constexpr float FrameX = 34.0f;
        constexpr float FrameWidth = 250.0f;
        constexpr float BottomMargin = 20.0f;
        constexpr float PaddingY = 9.0f;
        constexpr float RowHeight = 26.0f;
        // 行の名前の x と文字の大きさ、値を置き始める x
        constexpr float LabelX = 46.0f;
        constexpr float LabelPixelSize = 2.0f;
        constexpr float ValueX = 104.0f;
        // ライト：電池の区切りの数・1区切りの幅・間・高さ、電池の頭（+極）の幅と高さ
        constexpr int BatteryCells = 10;
        constexpr float CellWidth = 12.0f;
        constexpr float CellGap = 3.0f;
        constexpr float CellHeight = 12.0f;
        constexpr float BatteryCapWidth = 3.0f;
        constexpr float BatteryCapHeight = 6.0f;
        // 息：細い線の高さと、長さを4つに分ける目盛りの数
        constexpr float BreathHeight = 4.0f;
        constexpr int BreathTicks = 4;
        constexpr float BreathTickHeight = 8.0f;
        const Color BatteryNormalColor = Color(0.42f, 0.82f, 0.48f, 0.95f);
        const Color StaminaNormalColor = Color(0.34f, 0.70f, 0.86f, 0.95f);
    }

    // ヒューズの行：ヒューズの形3つ・「1/3」の数。拾った瞬間は真ん中に大きく出して、この行へ吸い込ませる
    namespace FuseLayout
    {
        // ヒューズの形：並べる間隔、大きさの倍率、「1/3」の数の x と文字の大きさ
        constexpr float SlotSpacing = 36.0f;
        constexpr float SlotScale = 1.25f;
        constexpr float CountX = 214.0f;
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

    // 調べる操作：照準のすぐ右に、キーの枠と操作の名前を出す（前は画面の下の中央で、目を離さないと読めなかった）
    namespace InteractionPromptLayout
    {
        // 照準からの間、キーの枠の大きさ、キーの印の大きさと枠の中の位置
        constexpr float OffsetX = 24.0f;
        constexpr float KeyBoxSize = 30.0f;
        constexpr float KeyGlyphSize = 14.0f;
        constexpr float KeyGlyphInset = 8.0f;
        // 名前の文字：キーの枠との間、文字の大きさ、後ろの地の左右の余白（壁や扉の色に負けないよう、地はほかの欄より濃い）
        constexpr float TextGap = 10.0f;
        constexpr float TextPixelSize = 2.5f;
        constexpr float TextPadding = 6.0f;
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
    // 点滅と電波のちらつきに使う時計
    m_HudTime += Application::GetDeltaTime();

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
            : ReticleLayout::IdleColor);

    DrawObjective(objectiveText);
    DrawEvidenceCount();
    DrawReticle(hasInteractionTarget, reticleColor);
    DrawTerminal(player, fuseCount);
    DrawInteractionPrompt(interactionPrompt, interactionLocked);
    DrawBatteryNotice(player);
    // 拾ったヒューズが飛ぶ演出は、ほかの表示の上に重ねる
    DrawFuseCollectFly(fuseCount);

    Flush();
}

void Hud::AddCornerFrame(float x, float y, float width, float height, const Color& color)
{
    using namespace TerminalStyle;
    const float length = (std::min)({ CornerLength, width * 0.5f, height * 0.5f });
    const float t = CornerThickness;
    const float right = x + width;
    const float bottom = y + height;
    // 左上・右上・左下・右下の順に、横の線と縦の線を1本ずつ
    AddRectangle(x, y, length, t, color);
    AddRectangle(x, y, t, length, color);
    AddRectangle(right - length, y, length, t, color);
    AddRectangle(right - t, y, t, length, color);
    AddRectangle(x, bottom - t, length, t, color);
    AddRectangle(x, bottom - length, t, length, color);
    AddRectangle(right - length, bottom - t, length, t, color);
    AddRectangle(right - t, bottom - length, t, length, color);
}

void Hud::AddTerminalPanel(float x, float y, float width, float height, const Color& frameColor, std::string_view legend)
{
    using namespace TerminalStyle;
    AddRectangle(x, y, width, height, Fill);
    AddCornerFrame(x, y, width, height, frameColor);
    if (legend.empty())
    {
        return;
    }
    // 見出しの前の四角は、受信しているように1秒ごとに点いたり消えたりする
    const float legendY = y - LegendRise;
    if (std::fmod(m_HudTime, BlinkPeriod) < BlinkPeriod * 0.5f)
    {
        AddRectangle(x, legendY + (LegendPixelSize * GlyphRows - BlinkDotSize) * 0.5f, BlinkDotSize, BlinkDotSize, frameColor);
    }
    AddText(x + BlinkDotSize + BlinkDotGap, legendY, legend, LegendPixelSize, PhosphorDim);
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

        AddTerminalPanel(LeftMargin, TopMargin, objectiveWidth, ObjectiveLayout::PanelHeight, objectiveColor, "受信中の指示");
        AddText(ObjectiveLayout::TextX, ObjectiveLayout::TextY, objectiveText, ObjectiveLayout::TextPixelSize, objectiveColor);
    }
}

void Hud::DrawEvidenceCount()
{
    using namespace TopRightNoticeLayout;
    const float screenWidth = GetCanvasWidth();

    // 電波の強さ：影が近いほど棒が減り（4本→0本）、近い間は本数が細かくちらつく。0本なら「圏外」
    const float threat = std::clamp(m_SignalThreat, 0.0f, 1.0f);
    int bars = static_cast<int>(std::lround(static_cast<float>(SignalBarCount) * (1.0f - threat)));
    if (threat > SignalFlickerThreat)
    {
        // 時間を区切った番号から作る、決まった乱れ（同じコマの間は同じ本数）
        const unsigned frame = static_cast<unsigned>(m_HudTime / SignalFlickerSeconds);
        const unsigned hash = (frame * 2654435761u) >> 29;
        bars -= static_cast<int>(hash % 2u);
    }
    bars = std::clamp(bars, 0, SignalBarCount);
    const Color signalColor = bars >= 3 ? TerminalStyle::Phosphor
        : (bars == 2 ? TerminalStyle::Warning : TerminalStyle::Danger);
    const std::string_view signalLabel = bars == 0 ? "圏外" : "電波";

    // 記録の数（任意で探す物なので、必ず進める目的より控えめに出す）
    Core::Game* game = Core::Game::GetInstance();
    const int evidenceCount = game != nullptr
        ? (std::clamp)(game->GetEvidenceCollected(), 0, Core::GameState::TotalEvidenceCount)
        : 0;
    const std::string evidenceText =
        "記録 " + std::to_string(evidenceCount) + "/" +
        std::to_string(Core::GameState::TotalEvidenceCount);
    const Color evidenceColor = evidenceCount >= Core::GameState::TotalEvidenceCount
        ? EvidenceCompleteColor
        : EvidenceProgressColor;

    // 右から並べる：［電波 ▂▄▆█］［▣ 記録 0/4］
    const float labelWidth = TextWidth(signalLabel, TextPixelSize);
    const float barsWidth = static_cast<float>(SignalBarCount) * (SignalBarWidth + SignalBarGap) - SignalBarGap;
    const float signalWidth = labelWidth + SignalLabelGap + barsWidth;
    const float evidenceWidth = m_EvidenceVisible
        ? SectionGap + TapeWidth + TapeGap + TextWidth(evidenceText, TextPixelSize)
        : 0.0f;
    const float contentWidth = signalWidth + evidenceWidth;
    const float contentX = screenWidth - contentWidth - RightMargin;
    const float panelY = EvidencePanelY + m_TopRightOffset;
    const float textY = EvidenceTextY + m_TopRightOffset;
    const float textBottom = textY + GlyphRows * TextPixelSize;

    AddTerminalPanel(contentX - NoticePadding, panelY, contentWidth + NoticePadding * 2.0f, PanelHeight, signalColor, {});
    AddText(contentX, textY, signalLabel, TextPixelSize, signalColor);
    const float barsX = contentX + labelWidth + SignalLabelGap;
    for (int i = 0; i < SignalBarCount; ++i)
    {
        const float height = SignalBarMinHeight + SignalBarStep * static_cast<float>(i);
        AddRectangle(barsX + static_cast<float>(i) * (SignalBarWidth + SignalBarGap), textBottom - height,
            SignalBarWidth, height, i < bars ? signalColor : HudPalette::Inactive);
    }

    if (m_EvidenceVisible)
    {
        // カセットテープの形（外の枠と2つのリール）と「記録 0/4」
        const float tapeX = contentX + signalWidth + SectionGap;
        const float tapeY = textBottom - TapeHeight - (GlyphRows * TextPixelSize - TapeHeight) * 0.5f;
        AddRectangle(tapeX, tapeY, TapeWidth, TapeStroke, evidenceColor);
        AddRectangle(tapeX, tapeY + TapeHeight - TapeStroke, TapeWidth, TapeStroke, evidenceColor);
        AddRectangle(tapeX, tapeY, TapeStroke, TapeHeight, evidenceColor);
        AddRectangle(tapeX + TapeWidth - TapeStroke, tapeY, TapeStroke, TapeHeight, evidenceColor);
        const float reelY = tapeY + (TapeHeight - TapeReelSize) * 0.5f;
        AddRectangle(tapeX + TapeReelInset, reelY, TapeReelSize, TapeReelSize, evidenceColor);
        AddRectangle(tapeX + TapeWidth - TapeReelInset - TapeReelSize, reelY, TapeReelSize, TapeReelSize, evidenceColor);
        AddText(tapeX + TapeWidth + TapeGap, textY, evidenceText, TextPixelSize, evidenceColor);
    }
}

void Hud::DrawReticle(bool hasInteractionTarget, const Color& reticleColor)
{
    using namespace ReticleLayout;
    const float centerX = GetCanvasWidth() * 0.5f;
    const float centerY = GetCanvasHeight() * 0.5f;

    // 普段は小さな点だけ。調べられる物を見ているときは、点のまわりを四隅の枠で囲む
    AddRectangle(centerX - DotSize * 0.5f, centerY - DotSize * 0.5f, DotSize, DotSize, reticleColor);
    if (!hasInteractionTarget)
    {
        return;
    }
    const float left = centerX - TargetHalfSize;
    const float top = centerY - TargetHalfSize;
    const float right = centerX + TargetHalfSize;
    const float bottom = centerY + TargetHalfSize;
    const float length = TargetCornerLength;
    const float t = StrokeWidth;
    AddRectangle(left, top, length, t, reticleColor);
    AddRectangle(left, top, t, length, reticleColor);
    AddRectangle(right - length, top, length, t, reticleColor);
    AddRectangle(right - t, top, t, length, reticleColor);
    AddRectangle(left, bottom - t, length, t, reticleColor);
    AddRectangle(left, bottom - length, t, length, reticleColor);
    AddRectangle(right - length, bottom - t, length, t, reticleColor);
    AddRectangle(right - t, bottom - length, t, length, reticleColor);
}

void Hud::DrawTerminal(const Player& player, int fuseCount)
{
    using namespace TerminalLayout;
    const float screenHeight = GetCanvasHeight();

    // 出す行（上から）：ヒューズ（ヒューズのある面だけ）・ライト・息（走れる間だけ）
    const bool showFuses = fuseCount >= 0;
    const bool showBreath = player.IsSprintAllowed();
    const int rows = (showFuses ? 1 : 0) + 1 + (showBreath ? 1 : 0);
    const float frameHeight = PaddingY * 2.0f + RowHeight * static_cast<float>(rows);
    const float frameY = screenHeight - BottomMargin - frameHeight;

    // 電池が2割以下なら、枠も赤くして知らせる
    const float batteryRate = std::clamp(player.GetBattery() / GaugeMaximum, 0.0f, 1.0f);
    const Color frameColor = batteryRate <= BatteryDangerRate ? TerminalStyle::Danger : TerminalStyle::Phosphor;
    AddTerminalPanel(FrameX, frameY, FrameWidth, frameHeight, frameColor, "調査員の端末");

    float rowTop = frameY + PaddingY;
    const auto labelY = [](float top)
        {
            return top + (RowHeight - LabelPixelSize * GlyphRows) * 0.5f;
        };

    if (showFuses)
    {
        AddText(LabelX, labelY(rowTop), "ヒューズ", LabelPixelSize, HudPalette::Text);
        DrawFuseSlots(fuseCount, rowTop + RowHeight * 0.5f);
        rowTop += RowHeight;
    }
    else
    {
        DrawFuseSlots(fuseCount, 0.0f);
    }

    // ライト：電池の形（10の区切りと右の頭）。残りが半分以下で黄、2割以下で赤
    Color batteryColor = BatteryNormalColor;
    if (batteryRate <= BatteryDangerRate)
    {
        batteryColor = TerminalStyle::Danger;
    }
    else if (batteryRate <= BatteryWarningRate)
    {
        batteryColor = TerminalStyle::Warning;
    }
    AddText(LabelX, labelY(rowTop), "ライト", LabelPixelSize, HudPalette::Text);
    const float cellY = rowTop + (RowHeight - CellHeight) * 0.5f;
    const float filledCells = batteryRate * static_cast<float>(BatteryCells);
    for (int i = 0; i < BatteryCells; ++i)
    {
        const float cellX = ValueX + static_cast<float>(i) * (CellWidth + CellGap);
        AddRectangle(cellX, cellY, CellWidth, CellHeight, HudPalette::Inactive);
        const float fill = std::clamp(filledCells - static_cast<float>(i), 0.0f, 1.0f);
        if (fill > 0.0f)
        {
            AddRectangle(cellX, cellY, CellWidth * fill, CellHeight, batteryColor);
        }
    }
    const float batteryRight = ValueX + static_cast<float>(BatteryCells) * (CellWidth + CellGap) - CellGap;
    AddRectangle(batteryRight + 1.0f, rowTop + (RowHeight - BatteryCapHeight) * 0.5f,
        BatteryCapWidth, BatteryCapHeight, HudPalette::Inactive);
    rowTop += RowHeight;

    // 息（スタミナ）：細い線と目盛り。4割以下で黄、2割以下で赤。走れない間は行ごと出さない
    if (showBreath)
    {
        const float staminaRate = std::clamp(player.GetStamina() / GaugeMaximum, 0.0f, 1.0f);
        Color staminaColor = StaminaNormalColor;
        if (staminaRate <= StaminaDangerRate)
        {
            staminaColor = TerminalStyle::Danger;
        }
        else if (staminaRate <= StaminaWarningRate)
        {
            staminaColor = TerminalStyle::Warning;
        }
        AddText(LabelX, labelY(rowTop), "息", LabelPixelSize, HudPalette::Text);
        const float lineY = rowTop + (RowHeight - BreathHeight) * 0.5f;
        AddRectangle(ValueX, lineY, batteryRight - ValueX, BreathHeight, HudPalette::Inactive);
        if (staminaRate > 0.0f)
        {
            AddRectangle(ValueX, lineY, (batteryRight - ValueX) * staminaRate, BreathHeight, staminaColor);
        }
        const float tickY = rowTop + (RowHeight - BreathTickHeight) * 0.5f;
        for (int i = 0; i <= BreathTicks; ++i)
        {
            const float tickX = ValueX + (batteryRight - ValueX - TerminalStyle::CornerThickness) *
                static_cast<float>(i) / static_cast<float>(BreathTicks);
            AddRectangle(tickX, tickY, TerminalStyle::CornerThickness * 0.5f, BreathTickHeight, TerminalStyle::PhosphorDim);
        }
    }
}

void Hud::DrawFuseSlots(int fuseCount, float rowCenterY)
{
    // 負の個数を「ヒューズの表示なし」として扱い、ヒューズのない面でも同じ端末の表示を使っている。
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

    // ヒューズの形3つ・「1/3」の数（3本そろうと数を金色にする）。飛ぶ演出の着く先にするため、上の端を覚えておく
    m_FuseSlotY = rowCenterY - FuseLayout::IconHeight * FuseLayout::SlotScale * 0.5f;
    for (int i = 0; i < FuseSlotCount; ++i)
    {
        const float slotX = TerminalLayout::ValueX + static_cast<float>(i) * FuseLayout::SlotSpacing;
        const float slotY = m_FuseSlotY;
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
    AddText(FuseLayout::CountX, rowCenterY - GlyphRows * FuseLayout::CountPixelSize * 0.5f,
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

    // 真ん中の位置と、着く先（左下の端末のヒューズの行の真ん中）
    const Vector2 center(screenWidth * 0.5f, screenHeight * FuseLayout::FlyCenterHeightRate);
    const Vector2 target(
        TerminalLayout::ValueX + static_cast<float>(m_FuseFlyIndex) * FuseLayout::SlotSpacing +
            FuseLayout::IconWidth * FuseLayout::SlotScale * 0.5f,
        m_FuseSlotY + FuseLayout::IconHeight * FuseLayout::SlotScale * 0.5f);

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
        Color frameColor = m_FuseFlyIndex + 1 >= FuseSlotCount ? FuseLayout::CompleteColor : TerminalStyle::Phosphor;
        frameColor.w *= textAlpha;
        Color fillColor = TerminalStyle::Fill;
        fillColor.w *= textAlpha;
        const float panelX = (screenWidth - textWidth) * 0.5f - pad;
        const float panelY = textY - pad;
        const float panelWidth = textWidth + pad * 2.0f;
        const float panelHeight = GlyphRows * FuseLayout::FlyTextPixelSize + pad * 2.0f;
        AddRectangle(panelX, panelY, panelWidth, panelHeight, fillColor);
        AddCornerFrame(panelX, panelY, panelWidth, panelHeight, frameColor);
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

void Hud::DrawInteractionPrompt(std::string_view interactionPrompt, bool interactionLocked)
{
    using namespace InteractionPromptLayout;
    if (interactionPrompt.empty())
    {
        return;
    }
    const float centerX = GetCanvasWidth() * 0.5f;
    const float centerY = GetCanvasHeight() * 0.5f;

    // 押すキーと、実行される操作の名前を、照準のすぐ右に並べている（目を離さずに読めるように）。
    // ボタン名だけでは、拾う・開ける・脱出するのどれが起きるか分からなかったため、名前も出す
    const Color promptColor = interactionLocked ? LockedTextColor : HudPalette::Text;
    const Color frameColor = interactionLocked ? LockedTextColor : TerminalStyle::Phosphor;
    const float keyX = centerX + OffsetX;
    const float keyY = centerY - KeyBoxSize * 0.5f;
    AddRectangle(keyX, keyY, KeyBoxSize, KeyBoxSize, HudPalette::Panel);
    AddCornerFrame(keyX, keyY, KeyBoxSize, KeyBoxSize, frameColor);
    // コントローラーがつながっていればA、なければEの印を出している
    if (Input::IsControllerConnected())
    {
        AddLetterA(keyX + KeyGlyphInset, keyY + KeyGlyphInset, KeyGlyphSize, promptColor);
    }
    else
    {
        AddLetterE(keyX + KeyGlyphInset, keyY + KeyGlyphInset, KeyGlyphSize, promptColor);
    }

    const float textX = keyX + KeyBoxSize + TextGap;
    const float textWidth = TextWidth(interactionPrompt, TextPixelSize);
    AddRectangle(textX - TextPadding, keyY, textWidth + TextPadding * 2.0f, KeyBoxSize, HudPalette::Panel);
    AddText(textX, centerY - GlyphRows * TextPixelSize * 0.5f, interactionPrompt, TextPixelSize, promptColor);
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
        const float noticeWidth = TextWidth(batteryNotice, TopRightNoticeLayout::TextPixelSize);
        const float noticeX = screenWidth - noticeWidth - RightMargin;
        AddTerminalPanel(noticeX - NoticePadding, TopMargin + m_TopRightOffset,
            noticeWidth + NoticePadding * 2.0f, TopRightNoticeLayout::PanelHeight, batteryNoticeColor, {});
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

// 死亡演出（審査会「怖さがない」「死ぬ要素」への対応）：電波障害のような横の帯を画面全体に重ね、
// showText の間だけ中央に「SIGNAL LOST」を赤と青緑のにじみで出している。
// 色のにじみ・帯の考え方は1面の前の導入の「通信途絶」と同じ（SignalTextLayout、HudText.h）。
void Hud::DrawDeathStatic(float noiseStrength, bool showText)
{
    using namespace HudText;
    using namespace SignalTextLayout;

    const float noise = (std::clamp)(noiseStrength, 0.0f, 1.0f);
    if (noise <= 0.0f)
    {
        return;
    }

    // 文字の大きさと横のずれの幅、帯の本数・出る確率・高さの幅、帯の色（ほぼ黒いにじんだ緑）
    constexpr float DeathTextPixelSize = 7.0f;
    constexpr float DeathTextJitter = 30.0f;
    constexpr int DeathBandCount = 14;
    constexpr float DeathBandSeedStep = 7.3f;
    constexpr float DeathBandShowLevel = 0.45f;
    constexpr float DeathBandHeightRange = 8.0f;
    const Color DeathBandColor(0.0f, 0.004f, 0.003f, 0.9f);

    m_Vertices.clear();
    const float screenWidth = GetCanvasWidth();
    const float screenHeight = GetCanvasHeight();
    const float noiseStep = std::floor(m_HudTime * NoiseStepsPerSecond);

    // 画面全体に乱れた帯を重ねている（出るかどうかも乱数で決め、ノイズが弱い間は帯もまばらにしている）
    for (int band = 0; band < DeathBandCount; ++band)
    {
        const float seed = noiseStep * BarSeedStep + static_cast<float>(band) * DeathBandSeedStep;
        if (NoiseHash(seed + 9.0f) > DeathBandShowLevel)
        {
            const float y = NoiseHash(seed) * screenHeight;
            const float height = BarHeightBase + NoiseHash(seed + 1.0f) * DeathBandHeightRange;
            AddRectangle(0.0f, y, screenWidth, height, Faded(DeathBandColor, noise));
        }
    }

    if (showText)
    {
        constexpr std::string_view DeathText = "SIGNAL LOST";
        const float width = TextWidth(DeathText, DeathTextPixelSize);
        const float x = (screenWidth - width) * 0.5f + (NoiseHash(noiseStep) - 0.5f) * DeathTextJitter * noise;
        const float y = (screenHeight - DeathTextPixelSize * GlyphRows) * 0.5f;
        AddText(x - SignalLostSplit * noise, y, DeathText, DeathTextPixelSize, Faded(SignalLostCyan, noise));
        AddText(x, y, DeathText, DeathTextPixelSize, Faded(SignalLostRed, noise));
    }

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
