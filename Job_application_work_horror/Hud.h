// ============================================================================
// ファイルの役割: 目的・操作のヒント・電池の残りなど、ゲーム画面に重ねるUI（HUD）を描いている。
// 主な技術: 四角形を並べた2D描画、ドット絵の英数字フォントとGDIで作る日本語の文字、画面の端を基準にした配置、状態に応じた表示
// ============================================================================

#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "KeypadLock.h"
#include "Shader.h"
#include "VertexBuffer.h"

class Player;
class Camera;

// HUDの描画をまとめたクラス。各画面の描画関数が四角形の頂点をためて、Flushでまとめて1回で描いている。
class Hud
{
public:
    // シェーダーと、頂点をためるバッファを作っている
    void Init();
    // 遊んでいる間のHUD（目的・記録の数・照準・ヒューズ・電池・スタミナ・調べる操作・電池の通知）を描いている
    void Draw(
        const Player& player,
        int fuseCount,
        std::string_view interactionPrompt,
        std::string_view objectiveText);
    // タイトル画面を描いている（ベスト記録があれば表示し、selectedStage（0 = 1面（森から）、1 = 2面、2 = 1面（森を飛ばす））の面を選んだ形で描いている。noise（0〜1）で題名の文字を電波が乱れたように崩している）
    void DrawTitle(
        float time,
        bool hasClearRecord,
        float bestClearTimeSeconds,
        int bestCaughtCount,
        int selectedStage,
        float noise);
    // 1面の前の導入（IntroScene）で描く内容：受信記録の見出しと、タイプ途中の3行、「通信途絶」、目的の画面、電波の乱れ
    struct IntroView
    {
        float Time = 0.0f;
        float Noise = 0.0f;
        std::string_view Header;
        float HeaderAlpha = 0.0f;
        std::vector<std::string> Lines;
        float LinesAlpha = 0.0f;
        std::string_view SignalLost;
        float SignalLostAlpha = 0.0f;
        std::string_view MissionLead;
        std::string_view MissionGoal;
        float MissionAlpha = 0.0f;
        bool HideBackdrop = false;
    };
    // 1面の前の受信記録と目的を描く。玄関から来た場合は黒い背景に目的だけを描く。
    void DrawIntro(const IntroView& view);
    // 無線の字幕（外の森の ForestRadio、1面の Stage1Transmissions）で描く内容：見出し、タイプ途中の1行、「通信途絶」、電波の乱れ。
    // Recording が true なら、無線ではなくボイスレコーダーの録音（印を琥珀色にして、点滅させない）
    struct RadioView
    {
        float Time = 0.0f;
        float Noise = 0.0f;
        std::string_view Header;
        std::string Line;
        float LineAlpha = 0.0f;
        std::string_view SignalLost;
        float SignalLostAlpha = 0.0f;
        bool Recording = false;
    };
    // 無線と録音の字幕を、画面の下の中央に描いている（何も流していなければ描かない）
    void DrawRadio(const RadioView& view);
    // リザルト画面を描いている（revealAmountで項目を順に表示している）
    void DrawResult(
        float revealAmount,
        float clearTimeSeconds,
        int caughtCount,
        int anomaliesHandled,
        int puzzleMistakes,
        int chargersUsed,
        int evidenceCollected,
        int wallWritingsRead,
        int recordingsPlayed,
        bool hiddenRoomEscaped,
        std::string_view stage2Anomalies,
        bool newBestTime,
        bool newBestCaught);
    // 章の始まりに出す、章の名前と副題のカードを描いている
    void DrawChapterCard(
        std::string_view chapter,
        std::string_view subtitle,
        float elapsedSeconds);
    // 目的地の方向を示す矢印を描いている
    void DrawObjectiveGuide(
        const Camera& camera,
        const DirectX::SimpleMath::Vector3& origin,
        const DirectX::SimpleMath::Vector3& target);
    // 2面の右上の状態パネル（周回・危険度・信号盤の段階）を描いている
    void DrawStage2Status(
        int completedLoops,
        float threatRate,
        bool exitReady,
        int signalStep,
        bool signalActive);
    // 監視カメラの映像を見ている画面を描いている（映像・カメラの名前・巡回の進み具合・失敗の回数など）
    void DrawSurveillanceFeed(
        ID3D11ShaderResourceView* feed,
        Shader& textureShader,
        float elapsedSeconds,
        std::string_view cameraLabel,
        int cameraIndex,
        int cameraCount,
        int roundsCleared,
        int requiredRounds,
        int mistakes,
        int mistakesUntilCaught,
        bool zoomed,
        bool showingReference,
        bool reportReady,
        bool wrongReportVisible);
    // 暗証番号の入力画面。wrongRateは不正解の直後に1から0へ下がり、枠を赤く点滅させている。
    void DrawKeypad(
        const KeypadLock::Digits& entered,
        int cursor,
        float wrongRate,
        int mistakes);
    // ロッカーに隠れている間の視界。扉の横長のすき間以外を暗くし、出る操作を表示している。
    // dangerRateは影の近さ（0〜1）で、近いほどすき間の縁が赤くにじむ。
    // breathLeftは残りの息（0〜1）、holdingは息を止めているか、exposureは呼吸を聞かれそうな度合い（0〜1）。
    // 影が近いときと息を止めているときだけ、息のゲージと「息を止める」操作を出している。
    void DrawHidingView(float elapsedSeconds, float dangerRate, float breathLeft, bool holding, float exposure);
    // 息を殺して影をやり過ごす操作の進み具合を描いている
    void DrawQuietRecovery(float progressRate, float cooldown, bool success, bool tooClose);
    // ポーズメニューを描いている（設定の各段階・選んでいる項目・今の階・経過時間・捕まった回数）
    void DrawPause(
        int brightnessLevel,
        int effectLevel,
        int lookSensitivityLevel,
        int volumeLevel,
        bool guideEnabled,
        int resolutionLevel,
        int selectedSetting,
        int floorNumber,
        float runTimeSeconds,
        int caughtCount);
    // まばたきのように画面全体を暗くしている
    void DrawBlink(float opacity, float maximumOpacity = DefaultBlinkMaxOpacity);
    // 死亡演出（審査会「怖さがない」「死ぬ要素」への対応）：電波障害のような横の帯を画面全体に重ね、
    // showText の間だけ中央に「SIGNAL LOST」を赤と青緑のにじみで出している。
    // noiseStrength・showText は CaughtSequence::GetDeathNoiseStrength / ShowDeathText をそのまま渡す。
    void DrawDeathStatic(float noiseStrength, bool showText);
    // ためた頂点を捨てている
    void Uninit();

    // 右上の電池の通知と「記録」を、この高さだけ下げて描いている。
    // 2面の状態パネル（DrawStage2Status）が右上にあるとき、重ならないように使っている。
    void SetTopRightOffset(float offset) { m_TopRightOffset = offset; }
    // 右上の「記録 0 / 4」を出すか（外の森は記録を置いていないので出さない）
    void SetEvidenceVisible(bool visible) { m_EvidenceVisible = visible; }
    // 右上の電波の本数を減らす、影の近さ（0〜1。1面は心拍と同じ影の近さ、2面は物音で寄ってくる影の危険度）
    void SetSignalThreat(float threat) { m_SignalThreat = threat; }
    // 2面の右上に縦に並ぶ「状態パネル（高さ58）」と「危険ゲージ（高さ40）」に、すき間（8ずつ）を足した高さ。
    // 危険ゲージは出たり消えたりするため、出ていないときも場所を空けておき、下の表示が上下に動かないようにしている。
    static constexpr float Stage2StatusReservedHeight = 58.0f + 8.0f + 40.0f + 8.0f;
    // 面の始まり：黒から明るくする秒数と、章のカード（DrawChapterCard）を出す秒数。カードが消えてから目的地の方向を出す
    static constexpr float IntroFadeSeconds = 0.65f;
    // まばたきで画面を暗くする濃さの上限（既定）
    static constexpr float DefaultBlinkMaxOpacity = 0.90f;
    static constexpr float ChapterCardSeconds = 4.20f;
    // 捕まったときに画面を暗くする強さ
    static constexpr float CaughtDarkness = 0.96f;
    // 無線の文字（森の無線・1面の無線と録音で共通）：行の文字が浮かぶ秒数、行が届いた瞬間の文字の乱れ（強さと消える秒数）、
    // 「通信途絶」の文字が消える秒数と、強く乱れる秒数
    static constexpr float RadioLineFadeInSeconds = 0.2f;
    static constexpr float RadioLineNoiseStrength = 0.55f;
    static constexpr float RadioLineNoiseSeconds = 0.5f;
    static constexpr float RadioSignalLostFadeSeconds = 0.6f;
    static constexpr float RadioSignalLostNoiseSeconds = 1.3f;

private:
    // 1回にためられる頂点の数の上限
    static constexpr size_t MaxVertices = 65536;

    // HUDの座標は「縦864の画面」を基準に、画素単位で決めてある。実際の描画解像度との比で
    // キャンバスの大きさを決め、画面の大きさが変わってもHUDが画面に対して同じ大きさに見えるようにしている。
    static constexpr float ReferenceHeight = 864.0f;
    // 文字1つの幅（文字の大きさの倍率に掛ける。5画素の字と1画素の間）
    static constexpr float GlyphAdvance = 6.0f;
    // 文字1つの高さ（文字の大きさの倍率に掛ける。7画素の行）
    static constexpr float GlyphRows = 7.0f;

    // DrawIntro の段階：暗い背景と走査線／受信記録の見出しと3行／中央の「通信途絶」／目的のパネルか飛ばし方
    void DrawIntroBackdrop(const IntroView& view, float screenWidth, float screenHeight);
    void DrawIntroTranscript(const IntroView& view, float left, float noise, float noiseStep);
    void DrawIntroSignalLost(const IntroView& view, float screenWidth, float noise, float noiseStep);
    void DrawIntroMission(const IntroView& view, float screenWidth, float screenHeight);
    // 文字列の表示上の幅（文字数 × 大きさ × 1文字の幅）
    static float TextWidth(std::string_view text, float pixelSize);
    // キャンバスの拡大率（描画解像度の高さ÷864）、キャンバスの幅（画面の縦横比に合わせて変わる）、高さ（常に864）
    static float GetCanvasScale();
    static float GetCanvasWidth();
    static float GetCanvasHeight();

    // タイトル画面の部品（DrawTitle から順に呼んでいる）：背景の帯と走査線・題名・面の選択（下の端の高さを返す）・操作と記録・右上の受信表示
    void DrawTitleBackground();
    void DrawTitleLogo(float time, float noise);
    float DrawTitleStageMenu(int selectedStage, const DirectX::SimpleMath::Color& promptColor);
    void DrawTitleFooter(float afterStages, const DirectX::SimpleMath::Color& promptColor,
        bool hasClearRecord, float bestClearTimeSeconds, int bestCaughtCount);
    void DrawTitleStatus(float time, float noise);

    // プレイ中の HUD の部品（Draw から順に呼んでいる）：左上の目的、右上の記録の数、中央の照準、左下のヒューズとゲージ、
    // 下の操作の表示、右上の電池の知らせ
    void DrawObjective(std::string_view objectiveText);
    void DrawEvidenceCount();
    void DrawReticle(bool hasInteractionTarget, const DirectX::SimpleMath::Color& reticleColor);
    // 左下の「調査員の端末」：ヒューズ（ヒューズのある面だけ）・ライト（電池の形）・息（走れる間だけ）を1つの枠に縦に並べている
    void DrawTerminal(const Player& player, int fuseCount);
    // 端末のヒューズの行（rowCenterY が行の真ん中の高さ）。拾ったヒューズが飛ぶ演出の時間も進めている
    void DrawFuseSlots(int fuseCount, float rowCenterY);
    // ヒューズを拾った瞬間に、画面の真ん中に大きく出したヒューズを、左下の枠の空いていた場所へ吸い込ませている
    void DrawFuseCollectFly(int fuseCount);
    // ヒューズの形（両端の真鍮の口金・ガラスの筒・中の線）を、左上 (x, y)・大きさの倍率 scale で四角形を並べて描いている。
    // collected が false なら、まだ持っていない印として暗い影だけを描く。alpha は全体の濃さ
    void AddFuseIcon(float x, float y, float scale, bool collected, float alpha);
    void DrawInteractionPrompt(std::string_view interactionPrompt, bool interactionLocked);
    void DrawBatteryNotice(const Player& player);

    // 色付きの四角形を1つためている（キャンバス座標）
    void AddRectangle(float x, float y, float width, float height, const DirectX::SimpleMath::Color& color);
    // 四隅だけの枠（無線機・計測器の画面の見た目）をためている
    void AddCornerFrame(float x, float y, float width, float height, const DirectX::SimpleMath::Color& color);
    // 薄い地と四隅の枠に、枠の上の小さな見出し（前で四角が点滅する）を付けた欄をためている。legend が空なら見出しなし
    void AddTerminalPanel(float x, float y, float width, float height,
        const DirectX::SimpleMath::Color& frameColor, std::string_view legend);
    // 操作ボタンの印として、「E」と「A」の形を四角形で組み立てている
    void AddLetterE(float x, float y, float size, const DirectX::SimpleMath::Color& color);
    void AddLetterA(float x, float y, float size, const DirectX::SimpleMath::Color& color);
    // 文字列をためている。英数字は5x7のドット絵、日本語はGDIで作った文字の画像を使っている
    void AddText(
        float x,
        float y,
        std::string_view text,
        float pixelSize,
        const DirectX::SimpleMath::Color& color);
    // 文字列を、画面の横の中央に置いてためている
    void AddCenteredText(float y, std::string_view text, float pixelSize, const DirectX::SimpleMath::Color& color);
    // 日本語の1文字（進む幅を返す）と、英数字の1文字をためている（AddText から呼んでいる）
    float AddJapaneseCharacter(float x, float y, wchar_t character, float pixelSize, const DirectX::SimpleMath::Color& color);
    void AddAsciiCharacter(float x, float y, char character, float pixelSize, const DirectX::SimpleMath::Color& color);
    // ためた頂点をGPUへ送り、まとめて描いている
    void Flush();
    // テクスチャ（監視カメラの映像など）を四角形に貼ってすぐに描いている
    void DrawTextureRectangle(
        ID3D11ShaderResourceView* texture,
        Shader& textureShader,
        float x,
        float y,
        float width,
        float height);

    // HUD用のシェーダー、頂点バッファ、ためている頂点、右上の表示を下げる高さ
    Shader m_Shader;
    VertexBuffer<VERTEX_3D> m_VertexBuffer;
    std::vector<VERTEX_3D> m_Vertices;
    float m_TopRightOffset = 0.0f;
    bool m_EvidenceVisible = true;
    // ヒューズの数を最後に見た値（-1 はまだ見ていない。面の始めから持っていた分は演出しない）、
    // 拾ったヒューズが左下へ飛ぶ演出の経過秒（負なら演出していない）と、飛んでいく先の枠の番号
    int m_ShownFuseCount = -1;
    float m_FuseFlyTimer = -1.0f;
    int m_FuseFlyIndex = 0;
    // 端末のヒューズの行の、ヒューズの形の上の端（飛ぶ演出の着く先）
    float m_FuseSlotY = 0.0f;
    // 点滅と電波のちらつきに使う、HUD を描いた時間の合計（秒）と、電波の本数を減らす影の近さ（0〜1）
    float m_HudTime = 0.0f;
    float m_SignalThreat = 0.0f;
};
