# 作業の引き継ぎ（2026年11月9日）

## 1面・2面に「本当の死亡演出」を足した（12月15日、Claude Code）
- 審査会の指摘：①怖さがない ②死ぬ要素を入れてもいい。1面の天井裏の足音・廊下の濁流・書類保管室の影と、2面の最後の追跡は、今までは驚かせるだけで、捕まっても何も失わず、繰り返すと「何も起きない」と分かってしまっていた。
- 死亡演出の中身を共通化（`CaughtSequence.h`）：`Reason` に `CeilingStalker`・`CorridorFlood`・`ArchiveStalker` を足し、`GetDeathNoiseStrength`（捕まってから0.3秒でノイズが最大）・`ShowDeathText`（0.15秒後から文字を出してよい）を追加。2面の最後の追跡・物音の影の捕まりと、監視カメラの確認（`StageSurveillanceController`）も、同じ関数で演出の進み具合を取るようにした。
- 見た目（`Hud::DrawDeathStatic`、`Hud.h/.cpp`）：画面全体に乱れた横帯のノイズを重ね、文字が出てよい間だけ中央に「SIGNAL LOST」をタイトル導入と同じ赤・青緑のにじみで出す（`HudText.h`・`SignalTextLayout` を流用）。右上の電波は、死亡演出の間は0本（圏外）まで落としてからノイズへつなげている（`SetSignalThreat`）。
- 1面の天井裏の足音・廊下の濁流・書類保管室の影：捕まった合図（`Caught`）が来たら、今までどおりの音・画面パルス・振動に加えて `StageScene::StartDeath` を呼ぶようにした（`StageSceneScares.cpp`・`StageSceneLoop.cpp`・`StageSceneRoomScares.cpp`）。`StartDeath` は操作を止め、既存の `GetCaughtCount`（リザルト・ポーズ画面に表示）へ数えるだけで、新しいカウンターは作っていない。
- 復帰先：1面は「最後にヒューズを取った地点」（`StageSceneProgress.cpp` の `UpdateFusePickup` で更新）。1本も取っていなければ、面が始まって最初の `Update` でのプレイヤーの位置を使う（決め打ちの座標は持たない）。ヒューズの本数やループを通った回数などの進行は変えていない。2面の最後の追跡はもともと `RestoreStage2Start` で周回の始めへ戻る作りだったので、そのまま流用した。
- 怖さの追加：復帰した直後も電波がすぐには全快しない余韻を残した（`m_DeathRecoveryGlow`、2.2秒かけて0へ。画面は暗くせず、ノイズだけ弱く残す）。「助かった」と同時に安心しきらない間を作る狙い。
- 判断したこと（確認をお願いしたい）：
  - 依頼文の「影 ShadowMan」は、4つ目の脅威として書類保管室（`ArchiveStalker`）の影のことだと解釈した。暗証番号の部屋（`Stage1EchoRoom`）と時間停止の部屋の影は対象に含めていない。範囲が違えば伝えてください。
  - 書類保管室の影は、今までは触れるたびに電池を奪うだけの資源管理の仕掛けだった。依頼どおり死亡演出も足したが、棚の迷路を探る最中に何度も触れる作りなら、死亡演出が厳しすぎる可能性がある。実際に触れてみて、必要なら「数回に1回だけ死亡にする」などへ調整したい。
  - 廊下の濁流には、もともと「その周回をやり直す（開始地点の部屋へ戻る）」という内部の仕組みが別にあった。これは今回触らず、そのまま残してある（死亡演出の戻り先とは別経路）。
- 確かめたこと：この環境にはコンパイラがなく、ビルドでの確認はできていない。触った12ファイルはすべて `tools/check-text-format.ps1` と同じ考え方で、改行（CRLF/LFを混ぜない）と BOM の有無を1ファイルずつ元のままに保っている（バイト単位で読み書きし、Edit/Write は使っていない）。**Release・Debug（x64）を警告0でビルドできるか、`--capture`（1面→2面）で死亡演出とSIGNAL LOSTの文字・電波の動きを見比べてほしい。**

## プレイ中の UI を「調査員の無線機・計測器の画面」に作り直した（12月13日、Claude Code）
- 審査会の指摘：UI をもっと凝ってほしい。作者が3案（無線機・計測器／ハンディカム／できるだけ消す）から①を選んだ。
- 共通（`Hud.cpp` の `TerminalStyle`・`AddCornerFrame`・`AddTerminalPanel`）：黒い四角の帯と左の色の縁をやめ、薄い地に四隅だけの枠を描き、枠の上に小さな見出し（前の四角が1秒ごとに点滅）を載せる。色は計測器の緑の蛍光色。
- 左上：目的は「受信中の指示」の見出しと四隅の枠。下の「目的地 前方　H ヒント」の欄（`HudScreens.cpp`）も同じ枠にした。高さは前のまま。
- 右上：「電波」と4本の棒、カセットテープの形と「記録 0/4」を1つの枠に並べた。電波は影の近さで本数が減り（1面は心拍と同じ `StageScene::ComputeThreatRate`、2面は `Stage2Scene::ComputeThreatRate`。`Hud::SetSignalThreat` で渡す）、近さが0.35を超えると細かくちらつき、0本で「圏外」。2本で黄、1本以下で赤。森は影がないので4本。電池の知らせと2面の状態パネル（`HudStage2.cpp`）も四隅の枠にした。
- 画面の真ん中の章のカード（「3回目を通過」など、`HudScreens.cpp`）と、下の無線・録音の字幕の帯（`HudStage2.cpp` の `RadioLayout`）も、左の色の縁をやめて同じ四隅の枠にした。字幕の帯は撮影の瞬間に入らなかったので見ていない。タイトル・ポーズ・リザルトの画面は、まだ前の見た目のまま。
- 照準：普段は小さな点だけ。調べられる物を見ると四隅の枠で囲む（緑、開かない物は赤）。
- 調べる操作：画面の下の中央から、照準のすぐ右（キーの枠と操作の名前）へ移した。赤い扉の上でも読めるよう、地はほかの欄より濃くした。
- 左下：「調査員の端末」の枠に、ヒューズ（ヒューズのある面だけ）・ライト（10の区切りと頭のある電池の形）・息（細い線と目盛り。前の「スタミナ」）を縦に並べた。電池が2割以下になると枠も赤くなる。拾ったヒューズが飛ぶ演出の着く先はこの行（`m_FuseSlotY`）。
- 確かめたこと：Release・Debug（x64）を警告0でビルド。`--capture`（1面→2面）と `--forest --capture` を前の画面と並べて見比べ、見出しと行の名前が小さすぎたので文字を大きくし、調べる操作の文字も大きくして地を濃くした。

## ヒューズが何本集まったか分かる表示にした（12月13日、Claude Code）
- 審査会の指摘：ヒューズが何個集まっているか分からない（前は左下の小さな四角3つだけだった）。
- `Hud.cpp`（`DrawFuseSlots`・`DrawFuseCollectFly`・`AddFuseIcon`）：左下の枠を電池のゲージと同じ幅にして、「ヒューズ」の文字、ヒューズの形（両端の真鍮の口金・ガラスの筒・中の光る線）3つ、「1/3」の数を並べた。持っていない分は暗い影だけ。3本そろうと数が金色になる。
- 拾った瞬間：画面の真ん中（高さの40%）に大きなヒューズと「ヒューズ 2/3」を出し（0.25秒で出て、0.95秒まで止まる）、そこから加速しながら左下の空いていた枠へ吸い込ませて小さくする（1.45秒で着く）。着いた枠は0.35秒光る。飛んでいる間は、その枠と数を1つ前のままにしておく。面の始めから持っていた本数は演出しない（`m_ShownFuseCount` が -1 の間）。
- `FuseBox.cpp`：足りないときに配電盤を見ると「ヒューズがあと2本必要（1/3）」のように、あと何本と今の本数を出す（ゲームの中の言い方に合わせて「個」ではなく「本」）。
- 確かめたこと：Release・Debug（x64）を警告0でビルド。`--capture` で左下の 0/3 と 3/3（金色）を見た。飛ぶ演出は、`// TEMPVERIFY` で3本目の演出を真ん中で止めて撮り、見た後に消した。配電盤の「あと何本」の文は撮影の道順で見ていない。

## デバッグ画面でレイトレを「つける／完全に消す」から選べるようにした（12月11日、Claude Code）
- `DebugUI.cpp`：「技術の比較」の「水たまりの反射」の一番上に「レイトレーシング：つける／完全に消す」を足した（`g_RayTracingMaster`）。
- 完全に消す：BVH を作る処理（`RayTracingScene::Update` に false）と、床・水たまりのレイ反射を止め、床の反射の方式を「なし」にする。下の反射の方式と「BVH のレイトレーシングで映す」は選べなくなる。2面の鏡は異変に使うので、部屋の形だけを映す前の方式で残る。
- つける：本編と同じ「レイ反射＋BVH」に戻す。撮影・計測の `--reflection`・`--raytracing off` はこれまでどおりデバッグ画面より強い。
- 確かめたこと：Release・Debug（x64）を警告0でビルドし、`make-release.ps1` で配布用の実行ファイルを作った（起動テストあり）。デバッグ画面の操作はキー入力を送れないので、画面での切り替えは作者が確かめる。

## 1面の最後のドアのまわりを整えた（12月11日、Claude Code）
- 作者の指摘：ドアの右の壁のランプがドアにかぶって見える、上の赤い表示がドアに重なっている。
- `assets/layout/stage1_props.txt`：右の壁のランプ `DoorLampLoopCorner` を消した。赤い表示 `place Stage1ExitSign` の高さを -52 から -45 にして、ドアの上の端（y=-49）より上の梁に付けた（開始地点の奥のドアの上の同じ表示も、この値から作るので一緒に動く）。
- 確かめたこと：Release をビルドし、`--capture` の「05m_1面_ループ廊下の突き当たりのドア」でランプが消え、赤い表示がドアの上の梁にあることを見た。「05o」の開始地点側も崩れていない。配置ファイルだけの変更なので、Debug のビルドはしていない。

## 就職作品α版（GM31 No.10）の提出物を作った（12月10日、Claude Code）
- 課題：①作品概要動画（MP4）②作品プレイ動画（MP4）③作品概要資料（PDF。志望方向・プラットフォーム・アピールポイント）④プロジェクト一式（ZIP）。12月20日まで。①③は Teams、②④は自分の Google ドライブ。
- `docs/presentation/就職作品α版/通信途絶_作品概要資料_α版.pdf`（11ページ）：表紙・志望方向とプラットフォーム・ゲームの流れ・見どころ6つ・性能と道具・生成AIとα版の状態。画像は12月10日の自動撮影（`--capture`・`--forest --capture`・`--title`）。
- 動画とまとめた提出物は `release\GM31_No10_提出_20261210\`（`.gitignore` で外れている）。①は字幕つき約2分35秒（タイトル→森→1面→2面の見どころ）、②は森と1面・2面の自動撮影を切らずにつないだ約5分25秒。どちらも音あり。
- 【要確認】志望方向は「ゲームプログラマー（グラフィックス・シェーダーを中心に）」と書いた。作者の希望と違えば直す。

## 自動撮影のプレイ動画に音を入れた（12月8日、Claude Code。raytracing ブランチ）

- 紹介映像（自動撮影のプレイ動画をそのまま使った物）に音がなかった。`VideoWriter` が映像だけを書き、撮影中は音量を0にしていたため。
- 新しい `CaptureAudio.h/.cpp`：マスタリングボイスに自作の XAPO を付けて音を写し取り、XAudio2 のエンジンを止めて動画の1コマごとに 1/30 秒分だけ動かす（映像とずれない）。`VideoWriter` に AAC の音のトラック（`Open` の `audioSampleRate`・`WriteAudio`）、`CaptureMode` がコマごとに書く。`Sound` は撮影のときだけマスタリングボイスを 48kHz で作る。`GamePersistence` は音を録るときだけ音量を1にする（スピーカーへの出力は XAPO が無音にする）。
- 確かめたこと：Release・Debug 警告0。`--forest --capture` で音のトラック（`soun`・`mp4a`）が入り、音のいちばん大きな値が 11412 / 32767（1回目は音量0のせいで 0 だった）。1面→2面の `--capture` も同じく音付き（記録の最後の `audio peak`）。
- 気をつけること：撮影は音を作るため、ほぼ実際の時間の速さでしか進まない（前は描ける速さで進んでいた）。音の出力の装置がない PC では、`CaptureAudio` が使えず、今までどおり映像だけの動画になる。技術デモ（GraphicsTechDemo）にも `VideoWriter` を写しているが、`audioSampleRate` を渡さなければ映像だけのまま。
- まだ確かめていないこと：作者が実際に再生して、音と映像の合い方（足音と歩き、扉の音と扉）を耳で確かめる。

## 壁・鉄・木・塗装の細かい凹凸（法線マップ）（12月10日、Claude Code）

- 評価会の講評「壁や鉄の物がまだしょぼい。法線マップなどでリアル感を」への対応。ほかの講評（ベンチマーク的なもの・霧をレイトレと組み合わせてもっと霧っぽく）はまだ。
- ブランチ：`raytracing` の 905a670 から `surface-normalmap` を切り、作業場所は `C:\Job_application_work_horror\normalmap`（`git worktree`）。`raytracing` の作業場所にあったコミットしていない変更（`VideoWriter`・`CaptureMode` など）には触っていない。
- 足したファイル：`SurfaceTextures.h/.cpp`、`shader/surfaceTextures.hlsli`、`tools/generate_surface_textures.py`、`assets/texture/surface/*.png`（4枚）。変えたファイル：`litTexturePS.hlsl`・`litTextureShared.hlsli`・`pbrLighting.hlsli`・`common.hlsl`・`renderingConfig.hlsli`・`Renderer.h/.cpp`・`RendererState.cpp`・`Game.h/.cpp`・`GameRendering.cpp`・`DebugUI.cpp`・`assets/layout/stage1_props.txt`（`shelfColor` を `metal 0.55 0.15` に）・プロジェクトファイル。
- 続けて、作者の「木箱とかドアとか天井のライトとかも」を受けて、木と塗装の画像を足し、マテリアルの `SurfaceKind` で貼る画像を選ぶようにした（`PropLayoutFile`・`Wall`・`Door.cpp`・`CeilingLight.cpp`、`stage1_props.txt` の `debrisColor`・`deskWood` と `forest_props.txt` の `doorColor` に `surface wood`）。扉・机・木箱の天板は撮影で前後を比べた。天井の照明の本体は撮影の距離では小さく、変化はほとんど見えない。
- 画像を作り直すとき：`python tools\generate_surface_textures.py`（numpy と Pillow が要る。`concrete`・`metal`・`wood`・`paint` を引数で選べる）。
- 確かめたこと：Release・Debug（x64）は警告0。`--capture` で前後を比べ、壁・柱に気泡の穴と型枠のすじ、棚に傷と小さな錆が出ることを見た。森（`--forest --capture`）は研究所の扉まわりがわずかに変わるだけ。`--benchmark` で本描画が 1面 +0.2〜0.4ミリ秒、2面 +0.1〜0.2ミリ秒（変更前は `raytracing` の作業場所の Release で測った）。
- まだ確かめていないこと：実機で F1 の「壁と鉄の細かい凹凸（法線マップ）」の欄を操作する（キー入力は送らない決まりなので、作者が確かめる）。2面の壁と棚は撮影の画像だけで見た。
- 次の候補：森の研究所の外壁（`facadeSurface.hlsli`）にもコンクリートの画像を貼る。近くで見たときのために、同じ画像を4倍の細かさでもう1段重ねる。木目の向きを物ごとに選べるようにする（今は画像の横＝ワールドの水平に流れるので、扉の縦の框も横の木目になる）。

## 配布する exe（Release）でもデバッグ画面（ImGui）を開けるようにした（12月5日、Claude Code）

- 企業の講評「ImGui を Debug だけでなく exe でも使えるように」への対応（講評への対応の順番：ImGui → 技術デモの場面 → 性能の表 → 技術の動画 → README の並べ替え）。
- `Job_application_work_horror.vcxproj`：Release（x64・Win32）にも `ENABLE_IMGUI` を定義し、imgui の .cpp 6つの「Release ではビルドしない」を外した。Release x64 のインクルードに `external\imgui` と `external\imgui\backends` を足した。
- 配置エディタ（`PropLayoutEditor::Draw`・`StageScene::DrawLayoutEditor`）は配置のファイルを書き換えるので、新しい定義 `ENABLE_LAYOUT_EDITOR`（Debug だけ）で分けた。Release の F1 には出ない。
- 画面は初めは閉じている（F1 で開く）ので、`--capture`・`--benchmark` の画像には映らない。`imgui_debug_layout.ini` は .gitignore 済み。
- 確かめたこと：Release・Debug（x64）は警告0。Release の `--capture` が前回と同じ画像（74枚中67枚が完全一致、残りも最大差1）。一時的な変更（TEMPVERIFY、消した）で画面を開いたまま Release で撮り、日本語と GPU の時間が出ることを見た。
- まだ確かめていないこと：実機で F1 を押して開け閉めし、マウスで操作する（キー入力は送らない決まりなので、作者が確かめる）。

## タイトル画面：はためく立入禁止のテープ・曲線のカメラ・稲光の影（12月2日、Claude Code）

- 学内コンテスト「就職作品タイトル画面」（GY31 No.08、12月12日まで）に向けた作業。課題の処理のうち、足りなかった「物体の運動・衝突」「ばね・布」「曲線」をタイトル画面で見えるようにした。
- `CautionTape.h/.cpp`（新規）：布の計算。`ForestScene::BuildWorld` が2本（両端を結んだ物・ちぎれた物）作る。置き場所は `forest_props.txt` の `place CautionTape*` と `prop CautionTapePost*`。
- `tools/generate-caution-tape.ps1`（新規）→ `assets/texture/caution_tape.png`。
- `ForestBackdrop`：場面の表に `Via`（ベジェ曲線）と `Lightning` を足し、最後の場面で稲光（3回）と懐中電灯の消灯をする。`TitleScene` の場面は5つ（60秒）。
- `ForestLightning.h`（新規）：`ForestScene.cpp` の中の稲光のクラスを移した。
- `CaptureMode`：`--title` で、タイトル画面だけを62秒撮って終わる（2.5秒ごとの静止画と動画）。
- 確かめたこと：Release・Debug（x64）は警告0。`--title` の撮影で、テープの動き・稲光の影・ループを画像で確かめた。
- まだ確かめていないこと：音つきの実機の見え方（自動撮影は音なし）。森の場面で歩いてテープを押しのける見え方（撮影の道順はテープを通らない）。
- 追加（12月2日、作者の希望）：テープを門柱2本（`LabGatePost*`）の間に張り直した（`place CautionTapeLeft/Right` の `size` が柱の太さと高さ。`ForestScene.cpp` の `MakeTapePost`・`TapeKnotOnSurface`）。`prop CautionTapePost*` は外した。タイトルの最後の場面と稲光の位置を門柱の手前へ動かした。
- 追加（同）：森の研究所の扉を1面の扉と同じモデルにした（`WallVisualModel.cpp` の表に `door` を足し、`forest_props.txt` の `LabDoor` を `model door` に）。`--forest` と `--title` の撮影で見た目を確かめた。Release・Debug は警告0。
- 直したこと（同、作者の依頼）：Unity の `GameModelCatalog.cs` が、prop のモデルの表をまだ `Wall.cpp` から読んでいた。表は11月の分割で `WallVisualModel.cpp` へ移っていたので、`model` の付いた物（棚・机・警告灯・森の木や岩・門柱・扉など）がすべて箱で表示されていた。`Wall*.cpp` をまとめて読むようにし、表が見つからないときは Unity のコンソールに警告を出す。同じ名前の部位の色（棚の `Handle` と扉の `Handle`）は先に書いた方を使い、扉の部位の色は `Door.cpp` の `PropModel::Append` から引く。

## 文書を短く見やすく整理した（12月1日、Claude Code）

- 作者の希望「GitHub の README などが長すぎて見にくい」への対応。
- 表に出る README.md（74行）・ARCHITECTURE.md（72行）・docs/AI_USAGE.md（59行）を短く書き直し、今までの長い版は消さずに `docs/詳細/` へ移した（README_詳細・ARCHITECTURE_詳細・AI_USAGE_詳細・HANDOFF・計測の記録）。
- AI への指示の下書きと数値の確認メモは `docs/内部メモ/` へ移した（提出用ソースには入れない。`make-source-package.ps1` の除外も合わせた）。
- 文書の一覧 `docs/README.md` を足した。移した文書の中の相対リンクは付け替え、リンク切れが0であることを確かめた。
- CLAUDE.md の文書の場所と「詳しいことは docs/詳細/ に書き、表の文書は短く保つ」決まりを直した。

## 1面の最後のドアの上の赤い表示と、光る物の明るさを Unity で調整できるようにした（12月1日、Claude Code）

- 作者の報告「1面の周回の終わりの、右のライトと上の赤いライトが Unity で調整できない」への対応。
- 赤い表示（`PropStage1ExitSign`）は位置も明るさもコードに決め打ちだったので、`stage1_props.txt` の `place Stage1ExitSign 193 -52 255 size 2 3.5 14 glow 60 2.2` から読むようにした。開始地点の奥のドアの表示（`PropStage1StartDoorSign`）は、最後のドアからの位置を周回と同じ90度の回転で写して決める（`Stage1Layout.cpp` の `placeDoorSigns`。読み直しにも付いてくる）。
- `PropPlacement` に `glow`（範囲・強さ）を足した（place 行でも書ける）。
- Unity：`glow` のある prop・place の子に「照らす光」（Point Light）を作り、その Range・Intensity を書き出す（`MapLayoutEditor.AttachGlowLight`・`WriteGlow`、`MapLayoutItem.HasGlow`）。右のライトは `DoorLampLoopCorner`（prop）で、場所は前から動かせたが、明るさを変える欄がなかった。
- 確かめたこと：Release・Debug（x64）は警告0。自動撮影（05m・05n）で、両方の表示が前と同じ位置で光っていることを見た。
- まだ確かめていないこと：Unity での読み込み・書き出し（Unity を開いて「1面を読み込む」→ 照らす光の値を変える →「配置ファイルへ書き出す」で、glow の値が変わるか）。

## デバッグ画面の「技術の比較（発表用）」と、技術を選んだ理由（12月1日、Claude Code）

- 講評会の指摘「デバッグの状態で DDGI や ACES を調整できるように」「なぜ入れたかを伝えられるように」に対応した。
- `DebugUI.cpp`：一番上に「技術の比較（発表用）」（`DrawTechniqueComparison`）。DDGI の使う・強さ、トーンマッピングの切り替えと曲線のグラフ、懐中電灯の影と水たまりの反射の方式の切り替え、GPU の時間、なぜ入れたかの説明。Windows の日本語のフォントを読むようにした。
- `DDGIVolume`・`ddgiCommon.hlsli`・`ddgiApplyCS.hlsl`：間接光の強さ（`IndirectIntensity`。空いていた余白を使ったので、定数バッファの大きさは同じ）。
- `TechDemo`：影と反射の方式を、デバッグ画面から切り替えられるようにした（`ShadowMap` は `GetShadowMode()` を読む）。
- `docs/技術を選んだ理由.md`：発表・面接で話す内容。
- 確かめたこと：一時的な変更（TEMPVERIFY、消した）でデバッグ画面を開いたまま自動撮影し、日本語・曲線・DDGI の強さ 0 と 3 の違いを画像で確かめた。Release・Debug（x64）は警告0。
- まだ確かめていないこと：影と反射の方式の切り替えの見た目（ビルドは通り、選んだ値はシェーダーへ渡しているが、画面では見ていない）。F1 で開いて確かめる。

## 雨の人影を小道の脇へ移した（11月27日、Claude Code）

- 作者の希望「もう少し脇道へそれて出てほしい。気づく人は気づくように」に合わせた。
- `ForestRainFigure.cpp`：立つ場所を「プレイヤーの約110先・小道の真ん中」から、決まった場所「小道の東の脇の枯れ木（ForestTree57）の手前、x = 23, z = -276」に変えた。小道の中心から約43離れていて、街灯の光も届かない。驚かせて崩れる距離は40 → 25、通り過ぎて崩れるまでの距離は10 → 40、立っている最長の秒数は40 → 60。
- `CaptureTours.cpp`：森の道順の人影の2枚を、人影の方を向いて撮るようにした。
- 確かめたこと：自動撮影で、人影の方を向くと枯れ木の手前に立つ輪郭が見え、照らし続けると崩れること。一時的に道順を変えて（TEMPVERIFY、元に戻した）、小道をまっすぐ歩いたときは、画面の右端の暗がりに頭と肩の輪郭がかすかに浮かぶだけだと確かめた。Release・Debug（x64）は警告0。
- まだ確かめていないこと：自分で遊んで、気づきにくすぎないか（気づかれなさすぎるなら、x を小道に寄せる）。

## 何が起きたか分からないところで視界がぼやける（11月27日、Claude Code）

- 原因：「恐怖でピントが奪われる」ぼけを、視界の狭まりと同じ強さ（心拍が聞こえ始める弱い緊張から）で起こしていた。緊張は、壁の向こうの見えない影の近さや、画面の外のノック（その後10秒かけて消える）でも上がるので、見える理由がないままぼけていた。森も、街灯や窓の明かりが消える出来事でぼけていた。
- `PostProcess::SetFearFocus`：渡された強さが 0.6 までは0、0.95 で一番強くなるようにした（なめらかな曲線）。視界の狭まりと心拍は変えていない。
- `ForestScene`：ぼけには、稲光の人影と雨の人影の恐怖だけを渡す（街灯・窓・草むらの出来事は視界の狭まりだけ）。
- 確かめたこと：一時的なログ（TEMPVERIFY、消した）で、自動撮影（森と1面→2面）の間に渡された強さと、ぼけの強さを書き出した。緊張が上がっていた所（15回に1回書き出し）は、森8回・1面→2面38回で、前はそのすべてでぼけていた。直した後は、森0回（強さは最大0.50）、1面→2面5回（強さ0.6以上の所だけ。最大0.79）。Release・Debug（x64）は警告0。\r\n- まだ確かめていないこと：自分で遊んで、ぼけてほしい所（懐中電灯が消えて人影が立つ・影がすぐ近く・雨の人影に近づきすぎる）でぼけるか。弱すぎれば `PostProcess.h` の `FearFocusStart`（0.6）を下げる。\r\n
## 起動すると「距離場のファイルを読めませんでした」で止まる（11月27日、Claude Code）

- 原因：ソリューションでビルドした exe の出力先（リポジトリ直下の `x64\Release`）に、9〜10月の古い `assets`・`shader`・`external`・`tools` が残っていた。`main.cpp` の `UseExecutableFolderWhenPackaged` は「exe の隣に assets と shader があれば配布用のフォルダ」とみなして作業フォルダを移すので、古い素材を読み、後から足した `assets/volume/self_body.sdfv` が見つからなかった。
- 古い4つのフォルダは消さずに `release\_old_x64_Release_20261127\` へ移した（どちらも git の外）。
- `UseExecutableFolderWhenPackaged` は、exe の隣に `THIRD_PARTY_NOTICES.txt`（`make-release.ps1` が必ず入れる）もあるときだけ、配布用のフォルダとみなすようにした。
- 「Release のビルドが通らない」は、エラーの画面を開いたままのゲームが exe を使っていて、上書きできなかった（LNK1104）ためと思われる。ゲームを閉じてからビルドする。
- 確かめたこと：Release・Debug（x64）は警告0。`make-release.ps1` で配布用のフォルダを作り直し、別の作業フォルダからの起動の確認（森の自動撮影）が通った。

## 扉が体を通り抜けないようにした（11月26日、Claude Code）

- 審査会の指摘「開くドアが貫通してしまう違和感」に対応した。ループ廊下の突き当たりのドアは、調べたプレイヤーのいる側へ開いていたため、扉板が体を通り抜けていた。開いている途中は当たり判定も切っていた。
- `Door::Interact` で、プレイヤーと反対の側へ開く向き（`m_OpenDirection`）を決める。扉板の向きは `Door::GetPanelYaw` にまとめた。
- `Door::ResolveCollision` は、開いている途中も今の角度の扉板で押し出す。
- ループ廊下で移った先の、開始地点の奥のドア（`StartOpeningQuietly`）にも、突き当たりのドアと同じ開く向きを渡す（`StageSceneLoop.cpp`）。渡さないと、奥のドアだけが元の向き（プレイヤーの側）へ開き、続きに見えなくなる。
- 確かめたこと：一時的なログ（TEMPVERIFY、消した）で、自動撮影のループ廊下のドアが反対の側へ開くこと、開いている途中に押し出していることを確かめた。道順は2面の最後まで進んだ。Release・Debug（x64）は警告0。
- まだ確かめていないこと：自分で遊んで、扉の向こう側から開けたときの見え方（扉の先に物があると、扉板がそこへ回り込むかもしれない）。

## 足音の反響（11月26日、Claude Code）

- 審査会の指摘「足音を反響させる」に対応した。足音・扉・物音・水音が、今いる場所の広さに合わせて響く。
- `SoundReverb.cpp`（新しいファイル。`Sound` の関数）：リバーブのエフェクトを掛けたサブミックスボイスを作り、反響させる音を、マスタリングボイスと反響のサブミックスボイスの両方へ送る。響き方は約0.5秒かけて目標へ近づける。
- `ReverbProbe`（新しいクラス）：部屋の形（`Renderer::GetRoomOcclusion`）に水平に16本の光線を当て、平均の距離・細長さ・一番近い壁から、響きの長さ・送る量・最初の反射の遅れ・部屋の大きさを決める。`Game::Update` が約0.2秒ごとに呼ぶ。部屋の形がない森は、ほとんど響かない。
- 確かめたこと：一時的なログ（TEMPVERIFY、消した）で、リバーブのボイスが作られ、値が送られていること、自動撮影の道順の各場所の値（森 0.8秒、倉庫 0.9〜1.1秒、廊下 2.1〜2.5秒、長い直線の廊下 最大3.7秒）を確かめた。送る量は、ほぼどこでも0.5前後と強めだったので、少し下げた（`SendBase`・`SendEnclosed`）。
- （12月5日に直した）起動によって、タイトルから大きな「びーっ」という音が鳴り続けた。反響のサブミックスボイスをモノラル入力・ステレオ出力にしていたため、XAudio2 のリバーブの出力の片方に初期化されていないメモリが混ざっていた。一時的に音量メーターを付けて起動を繰り返して測り（12回中4回で反響の出力が inf や 約9万）、入力をステレオにして直した（16回起動して一度も出ない）。素材のチャンネルを反響の左右へ送る行列は `SetReverbSend` にまとめた。音を聞いての確認はまだ（撮影モードは音を出さないため）。
- まだ確かめていないこと：実際に音を聞いての響きの強さ・長さ（強すぎ・長すぎなら `ReverbProbe.cpp` の `Send*`・`Decay*`、自分の足音だけなら `SoundReverb.cpp` の `CueSendScale`）。
- Release・Debug（x64）は警告0。

## 2面の揺れる裸電球の影（画質3）の確認（11月26日、Claude Code）

- 稲光の影を直したとき（`PointShadowMap::BeginFace` で合成を外した）に、2面の裸電球の影の見え方が変わっていないかを、画質3（`--capture <フォルダ> --effect-level 3`）で確かめた。
- 直す前と後の撮影は、2面のどの画像も明るさで最大3〜9段階の差（ほぼ同じ）。2面では、影を描くときの合成がもともと上書きだったので、この不具合は出ていなかった（森だけ、雨の加算の合成が残っていた）。
- 裸電球の影そのものも働いている：一時的に（TEMPVERIFY、消した）キューブマップを CPU へ読み戻すと、横の面では半分以上の画素に距離（近い所で範囲の0.42）が書かれていた。影のあり・なしで撮影の画像がほぼ同じなのは、撮影の場面では、影を落とす物（ロッカーなど）が壁に付いていて、影がほとんど見えないため。
- ついでに試した「裏表を捨てずに描く」設定は、結果が変わらなかったので戻した。コードの変更はない。
- 裸電球の影をもっと見せたいときは、廊下の中ほどに物（倒れた椅子・吊るした物など）を置くか、人影に影を落とさせるのがよい（今後の案）。

## 暗順応・恐怖でピントが奪われる・稲光の影（11月26日、Claude Code）

- 作者が選んだ画面効果とシェーダーの3つ（1 暗順応、4 恐怖でピントが奪われる、8 稲光で走る木の影）を作った。
- 暗順応とまぶしさ：`autoExposureCS.hlsl` が自動露出のバッファの [2]（暗さに慣れた度合い）と [3]（まぶしさ）を書き、`exposurePS.hlsl` が共通の `eyeAdaptation.hlsli`（新しい部品）で、照らされていない暗い所の色を青白い白黒へ移し、まぶしい間は露出を上げる。しきい値は `DARK_ADAPTATION_*`・`DAZZLE_*`。
- 恐怖でピントが奪われる：`PostProcess::SetFearFocus` を、`ShowFearVision`（1面・2面）と森の恐怖から、視界の狭まりと同じ強さで渡す。`crtOverlayPS` が深度（t2）から奥行きを戻し、画面の中央の奥行きから外れた所をぼかして重ねる（`crtOverlayParts.hlsli` の `GetDepthOfFieldLayer`）。b0 に `depthOfField` を足した。
- 稲光の影：`Game::RequestEventShadowLight` を足し、森の稲光が光っている間だけ、裸電球の影の仕組み（`PointShadowMap`）を稲光の位置で使う。画質2から付ける。
- 直した不具合：`PointShadowMap::BeginFace` が合成の設定を外していなかったため、距離のキューブマップに何も書けず、影が出ていなかった。撮影で、影のあり・なしの画像が1画素も違わないことから見つけ、上書きにした。森では、雨（加算の合成）の設定が残っていたために起きていた。2面の揺れる裸電球の影（画質3）は、後で確かめた（下の項目）。
- 撮影での確認：一時的に（TEMPVERIFY、消した）、ピントの効果を最大にした1面、暗順応を最大にした1面、稲光を出し続けた森を撮った。影のあり・なしの差の画像で、研究所の外壁に枝と庇の影が落ちていることを確かめた。地面に落ちる木の影は、稲光の光が地面まであまり届かないため、ほとんど見えない。暗順応の慣れる速さ、まぶしさ、ピントの強さの変わり方は、実際に遊んで確かめていない。
- Release・Debug（x64）は警告0。全部のシェーダーを fxc でコンパイルし、失敗0（警告は前からある所だけ）。

## 森の雨で輪郭が浮かぶ人影（11月26日、Claude Code）

- 作者が選んだギミック「雨で輪郭が浮かぶ見えない人影」を、森の小道の始まり（z = -375 を越えた所、約110先）に一度だけ置いた。`ForestRainFigure`（新しいクラス）が状態を進め、`ForestRain::SetFigure` で雨へ渡す。
- 描画：`rainVS.hlsl` に、雨粒・地面のしぶきの後ろの番号で、人の形（回転体の胴＋左右の脚＋垂らした両腕＋頭の球）の表面を伝う水の筋と、頭と肩のしぶきを足した（`MakeFigureDrop`・`MakeFigureStreak`・`MakeFigureSplash`）。真下の雨は止める。`RainDrawBuffer` の余りを `FigureStart`・`FigureVisibility` にし、`FigureFoot` を足した。
- 胸を2秒照らすと崩れ落ちて消える。40より近づくと驚かせて崩れる。計測モードでは出さない。
- 自動撮影：森の道順に2枚を足し、その後を5秒遅らせた。撮影で、人の形（頭・肩・腕・脚）が雨粒で浮かび、崩れると水が落ちることを確かめた。崩れるときの音と、近づいて崩れる場面は、実際に遊んで確かめていない。
- Release・Debug（x64）は警告0。`rainVS` は fxc で警告0。

## README のまとめ直し（11月26日、Claude Code）

- README（約135KB・555行）を、GitHub で最初に読む人向けに約12KBへまとめ直した。ゲームの画面 → 遊びの流れ → 怖さの仕掛け → 技術の見どころ（表）→ 操作 → ビルドと起動 → 文書の案内、の順。
- それまでの全文は `docs/README_詳細.md` へ移した（画像とリンクの場所だけ直し、中身は変えていない）。ARCHITECTURE の README へのリンクも、こちらへ向け直した。
- 画面の画像に、今の版の自動撮影（11月26日、明るさ・色は未加工）から6枚を足した（`docs/images/game_09`〜`game_14_*_20261126.png`。濁流・水に呑まれる視界・息をする壁・足音で浮かぶ輪郭・目で追う肖像画・鏡に映る人影）。
- これからは、README には新しい機能を「怖さの仕掛け」か「技術の見どころ」の1行で足し、細かい説明は `docs/README_詳細.md` と ARCHITECTURE に書く。

## 1面の静かな時間に起こる小さな恐怖と、周回ごとに腐っていく部屋（11月26日、Claude Code）

- 作者が選んだ6つ（10 扉の向こうのノック・14 懐中電灯が消えて人影・17 行く手の照明が消える・28 部屋が腐っていく・32 視界が狭まる怯え・34 一瞬だけ別の場所）を作った。
- `Stage1FearEvents`（新しいクラス）：ほかの演出が起きておらず（`IsAmbientSoundAllowed`）、影が近くない落ち着いた時間を数え、最初は40秒、その後は35〜60秒ごとに、ノック → 懐中電灯 → 照明 → 別の場所 の順で、今起こせるものを1つ起こす。描画・音に依存せず、合図（Cue）だけを返す。自動撮影・計測では起こさない。
  - ノック：後ろ（向きとの内積 -0.25 未満）の12〜50の距離にある閉じた扉（開始地点の奥の扉を除く）の内側から、軽く3回、間を置いて強く4回。
  - 懐中電灯：1.2秒ちらつき → 0.7秒消える → 点き直すと、懐中電灯で照らして見える所（16・12・9の順に調べる）に人影（`StageObjects::fearFigure`）が立っている → 0.45秒で消える。
  - 照明：前（内積0.7より大）の10〜160の距離で点いている天井の照明を、奥から手前へ0.7秒ごとに消し、5秒後に手前から点け直す。
  - 別の場所：0.09秒と0.16秒の2回、画面が血まみれの同じ景色になる（`PostProcess::SetOtherworld` → b0 の `submerge.yz` → `crtOverlayPS` の `GetOtherworldColor`。明るさを締めて赤へ移し、上から垂れる血の筋・染み・錆のざらつき・強い周辺の闇・帯ごとのずれを重ねる）。
  - 怯え（`GetFright`）：出来事の後、10秒かけて消える値。`UpdateTensionPulse` が危険度に混ぜるので、心拍・息づかい・視界の狭まり（既存の `SetFearVision`）が強まる。怯えが残っている間は次の出来事の時間を数えない。
- 部屋が腐っていく：`DEBUG_VIEW_BUFFER` の空きを `RoomDecay` にし（`Renderer::SetRoomDecay`）、周回ごとに0.34ずつ上げる。`wallSurface.hlsli` の壁の古さで、垂れ跡の列を増やして一部を血の垂れ跡にし、カビの塊を広げて高い所まで生やし、床際の水の跡を上げ、決まった血の跡を濃くする。2面・3面は0のまま。
- 値は `Stage1EventSettings.h` の `FearEvent*`・`FearKnock*`・`FearFigure*`・`FearLight*`・`FearOtherworld*`・`RoomDecayPerLoop`、出来事の秒数は `Stage1FearEvents.cpp`。
- 自動撮影で、一時的に（TEMPVERIFY、消した）腐り具合を最大にし、ループ廊下の突き当たりで別の場所を出し続け、左の倉庫で人影を立たせて見た目を確かめた。予定表の進み方・ノックの音・照明の消え方・消える懐中電灯は、実際に遊んで確かめていない。
- Release・Debug（x64）は警告0。

## 1面の濁流の前触れ・壁を這い上がる水・濡れた跡と、シェーダーの main の分割（11月26日、Claude Code）

- 字幕：濁流が押し寄せている間は、新しい無線を予約せず（`StageSceneEvents.cpp` の `RadioAllowed`）、流れている字幕も描かない（`StageSceneDraw.cpp`）。
- 前触れ：照明が消えてから波が見えるまでを1.6秒 → 3.6秒にした（`Stage1CorridorFlood.cpp` の `WarningSeconds`）。その間、右の通路の奥の轟音がだんだん大きくなり（`Cue::Strength`）、プレイヤーのまわりに天井から水滴が落ちる合図（`CueType::Drip`。音と床の水の小さな波）がだんだん増える。地鳴りの強さ（`GetTremor`）で、視界を細かく傾け、コントローラーを震わせる（値は `Stage1EventSettings.h` の `CorridorFloodTremor*`・`CorridorFloodDrip*`）。
  - 自動撮影：前触れが2秒延びた分、1面の道順の157秒以降のキーフレームと `EchoRoomRequestTime` を2秒遅らせた。
- 壁を這い上がる水：波の形（`corridorFloodWaveShape.hlsli`）で、壁に接している所（`GetWallContact`）は両端を下げず、波頭を最大1.7倍の高さまで這い上がらせる。
- 壁の濡れた跡：b12 に `FloodWallStain`（届いた一番手前の z・高さ・赤さ・濃さ）を足し（`WATER_CAUSTICS_BUFFER` は1280バイト）、`litTexturePS` で南北の廊下と右の通路の壁に、波打った上端の赤黒い湿りと線を描く。水が引いた後、45秒で乾く（`StageScene::UpdateFloodWallStain`）。
- 浸水した床の縁：先頭の縁だけを、細かいノイズと大きなうねりのノイズで崩し（壁際と奥の縁は壁まで水を届かせる）、右の通路の水との継ぎ目をなめらかな max でつないだ。赤い水の縁は幅4でぼかす（`wetFloorMaterialSettings.hlsli`）。
- シェーダーの main の分割：`wetFloorPS`（530行 → 271行）の5つの段階を `wetFloorStages.hlsli`、`litTexturePS`（440行 → 325行）の3つの段階を `litTextureStages.hlsli` へ。コンパイル結果は、60本のうち51本が分ける前と同じ。残りの9本（床と、litTexturePS を読む壁・肖像画・時計・扉・岩・樹皮・外壁・呼吸する壁）はレジスタの番号付けだけが違い、命令の数は同じ（床は2つ減）。分ける前と後で撮影した72枚は、1枚に明るさで最大2段階の差がある以外は同じ。
  - `[earlydepthstencil]`（印刷物の面）の直後に `#include` を置くと属性が main から外れるので、`#include` は属性の前に置いている。
- Release・Debug（x64）は警告0。濁流の場面は自動撮影で確認した。前触れの音・振動・視界の揺れは、実際に遊んで確かめていない。

## 長い関数とファイルの分割（11月26日、Claude Code）

- 120行を超えていた C++ の関数（3面を除く）を、段階ごとの関数に分けた。処理の中身と順番は変えていない。
  - `Sound::Init`（148行）→ `CreateAudioDevice`・`SetupSpatialAudio`・`LoadWave`。`LoadWave` はどの道で抜けてもファイルを閉じる。最初の COM の初期化に失敗したときも `Uninit` を通るようになった（以前は通らずに戻っていた）。
  - `Ground::Init`（144行）→ `BuildFloorGrid`・`CreateFloorResources`。
  - `WaterEffectSystem::BuildPuddles`（144行）→ 無名の名前空間の `PuddleHash21`・`PuddleHash22`・`MakeDropCandidate`・`FillRandomPuddles`（1面・森）・`FillFixedPuddles`（2面）。
  - `StageScene::SetupBreathingWall`（131行）→ `EnableBreathingWallFaces`・`AttachBreathingFixture`（取り付けのラムダをメンバー関数にした）。
  - `Stage1CorridorFlood::Update`（131行）→ `UpdateInflow`・`UpdateRushing`・`UpdateCaughtBlackout`・`UpdateRedness`・`PlayRushAt`・`CatchPlayer`。
  - `Stage1WestWing::Update`（130行）→ `UpdateProgress`・`PlayScheduledCues`・`UpdateInsideSounds`。
  - `Stage2Scene::UpdateFinalPursuit`（124行）→ `LeavePursuitFootprints`・`SwitchOffPassedLights`・`ApplyPursuitScreenEffects`・`PulsePursuitFeedback`。
  - `StaticMesh::LoadConverted`（120行）→ 無名の名前空間の `ReadConvertedHeader`・`ReadSubsets`・`AreSubsetsInRange`・`ReadTextureNames`。
- 続けて、100行を超えていた残りの関数（3面を除く）も分けた。
  - `ForestEvents::Update` → 街灯・研究所の窓・玄関の灯り・草むらの何か。`Player::Update` → `UpdateWithoutControl`・`UpdateFlashlightCameraAndHands`。`Camera::Update` → マウス視点の切り替え・マウス・スティック・方向キー（`MaxPitch` は無名の名前空間へ）。
  - `StageScene::Init` → `ResetProgressState`・`SetupStageSystems`。`StageScene::UpdateScareLightSequence` は「非常灯を移す」関数（`MoveEmergencyLight`）で繰り返しをまとめた。`Stage1EchoRoom::Update` → `UpdateArmed`・`UpdateDark`・`AdvancePulses`。
  - `Stage2Scene::UpdateUnseenPresence` → 照らしているか・足もと・影だけの姿・すれ違えたとき。`Stage2Scene::UpdateHiddenFromStalker` → 隠れた瞬間・探している影の気配・あきらめて去る。
  - `Hud::DrawIntro` → 背景・受信記録・「通信途絶」・目的のパネル（文字の幅は `Hud::TextWidth`）。`WaterEffectSystem::Init` → 水滴と波紋の形。`WaterEffectSystem::DrawWaterRipples` → しぶき・波紋1つ。`Wall::Init` → `BuildBoxMesh`・`AddBoxFace`。`GpuTimer::TryResolveFrame` → `ResolvePass`・`SeparateBloomFromPostProcess`。
  - 3面を除くと、100行を超える C++ の関数はない。シェーダーの main（wetFloorPS 530行・litTexturePS 440行・crtOverlayPS 435行）は分けていない。
- 700行を超えていたファイルも、役割ごとに分けた（新しいファイルは vcxproj と filters に登録済み）。
  - `Ground.cpp`（770行）→ 水面のメッシュを `GroundWaterSurfaces.cpp` へ。両方で使う `WaterSurfaceLift`・`LeakOutlineSegments` は Ground.h のクラスの定数にした。
  - `StageScene.cpp`（732行）→ 毎フレームの進行を `StageSceneProgress.cpp` へ。画面効果の基本の強さ3つ（`DistortionBase` など）は StageScene.h へ。
  - `Stage2Scene.cpp`（741行）→ 毎フレームの進行を `Stage2SceneProgress.cpp` へ。`StageSceneLoop.cpp`（726行）→ 呼吸する壁を `StageSceneBreathing.cpp` へ。
  - `HudScreens.cpp`（752行）→ 2面の状態・隠れている間の視界・息を潜める表示・無線の字幕を `HudStage2.cpp` へ。`Renderer.cpp`（707行）→ 状態・定数バッファ・描画先の作成を `RendererPipeline.cpp` へ。
  - `StageSurveillanceController.cpp`（737行）→ 映像の描画と異変を `StageSurveillanceFeeds.cpp` へ（`PatrolInputDelay` はヘッダーのクラスの定数へ）。`PostProcess.cpp`（733行）→ ブルームと自動露出を `PostProcessBloom.cpp` へ。
  - `crtOverlayPS.hlsl`（793行）→ 値と小さな関数を `crtOverlayParts.hlsli` へ（バイトコードは変更前と同じ）。
  - 移した関数だけが使う無名の名前空間の定数は一緒に移し、両方で使う値は二重に書かずにヘッダーへ出した。
  - 分けていないもの：`CaptureMode.cpp`（789行。無名の名前空間の状態を多くの関数で共有している）、`ForestGrass.cpp`（759行。ほかの作業の未コミットの変更がある）、3面。
- Release・Debug（x64）は警告0。無音の自動撮影を分ける前と画素で比べた。1面→2面の72枚は、タイトル（時刻の表示）と、時間が止まった部屋の1枚の数画素（最大9段階、平均0.003）以外は同じ（明るさで最大1段階の差の画像が数枚）。森の道順の8枚はまったく同じ。

## 1面の濁流の曲がり方・波の形・しぶきと、壁の凹凸（11月24日、Claude Code）

- 角の曲がり方：南北の廊下の東の壁（x=45）から半径40の円弧で曲がるようにした（`corridorFloodWaveConfig.hlsli`）。前は半径24で、内側の岸が半径6でほぼその場で回り、急に向きを変えて見えていた。当たり判定（`Stage1CorridorFlood`）も同じ値から計算している。
- 波の形：形の計算を `corridorFloodWaveShape.hlsli` にまとめた。高さ19の丸い山、上の方を少し前へ倒す、幅いっぱい（両端は86%から下げる）、幅の場所ごとの高さのむら。格子は56×48。
- 波の質感：暗い赤で透けて揺らぐ水にし、照り返し・白い泡を強め、縦の筋をまばらにした（`corridorFloodWavePS.hlsl`）。濁流の上では床の霧と光の筋も赤く吸わせ、後ろの水がピンクに見えないようにした（`wetFloorPS.hlsl`）。
- しぶき：波頭から520粒の水滴と霧を飛ばす（`corridorFloodSprayVS`・`PS`、`CorridorFloodWave::DrawSpray`）。
- 自動撮影：05w〜05wab を、角が見える廊下の西寄り（-35, 185）から撮るようにした。
- 壁・扉・家具の凹凸を弱め（`wallSurface.hlsli` の大きなうねり、`litTexturePS.hlsl` の凹凸の強さ・錆の凹凸）、床の白いもやを約3割薄くした（`horrorMist.hlsli`）。2面の壁にも効く。
- Release・Debug（x64）は警告0。無音の自動撮影で確認した。手動プレイは未確認。扉の細かいへこみが少し残っている。無線の字幕が波に重なる場面がある。

## 1面の濁流を通常進行で見られるようにする（11月23日、Codex）

- 西棟の排水か、どちらかの経路でヒューズ3本の回収を終え、南北の廊下の入口を越えると発生する。天井裏の足音は濁流が終わるまで待つ。プレイヤーが先に逃げても波は廊下の入口まで進む。
- 浸水範囲を廊下に渡した後は、西棟の現在の水位を床に反映し直す。暗証番号ルートで排水していない西棟にも水が戻る。
- Release・Debug（x64）は警告0・エラー0。無音の自動撮影では既存の手順でヒューズ3本の状態を用意し、濁流を強制発生させる操作を外した。通常の位置判定で波が迫ることと、追いつかれると水に呑まれる画面を目視確認した。各取得ルートの手動プレイは未確認。

## 1面の音で輪郭が浮かぶ真っ暗な部屋と、変わっていく手（11月23日、Claude Code）

- 音で輪郭が浮かぶ真っ暗な部屋（開始地点の部屋、x=-86〜86・z=-176〜-74。`Stage1EchoRoom`）
  - 2周目からの周回で、最後のドアから開始地点へ戻った瞬間に準備し（`AdvanceCorridorLoop` → `ArmOnLoopArrival`）、3秒以内に部屋の中にいれば真っ暗になる。赤い水に捕まって戻されたときなど、ほかの入り方では起きない。1回のプレイで一度だけ。
  - 真っ暗な間：部屋の照明を消し、懐中電灯を点かなくする（`Player::SetFlashlightBlocked`。スイッチを押すと音だけ鳴る）。
  - 歩くと12、走ると16ごとに音の輪（最大半径110・180、広がる速さ75）。人影（`Stage1EchoFigure`）は最後に聞いた音の所へ速さ15（走る音を聞くと24）で歩き、0.9秒ごとに小さな輪（半径34）を出す。距離10で触れられるか、部屋を出ると解ける。
  - 描き方：`Renderer::SetEchoPulses` で b11 の後ろ（`EchoPulses`・`EchoPulseStrength`）に毎フレーム書く（DDGI の作り直しの合図は増やさない）。`shader/echoPulse.hlsli` を `litTexturePS` と `wetFloorPS` の最後に足している。値は `Stage1EchoRoom.cpp`・`echoPulse.hlsli`・`Stage1EventSettings.h`。
  - はまった所：赤い水に捕まると開始地点へ戻されるため、最初は「部屋の中にいたら始める」にしていたところ、その瞬間に起きて一度きりの演出が終わっていた。戻った瞬間だけに変えた。また、輪が平らな面で暗すぎて、ほとんど見えなかった（明るさを上げた）。
- 変わっていく手（`FirstPersonHands`・`viewModelSkinPS`）
  - 変わり具合の目標は、1周目0.3・2周目0.6・3周目以降0.85・ヒューズ3本の後1.0。1秒に0.05ずつ近づく（`StageScene::UpdateHands`）。手の定数バッファの `State.w` で渡す。
  - 肌が青白くなり、手の甲にまだらな血管が浮き、指先と関節（頂点カラーの血色の印）が黒ずむ。影が近いほど、手が細かく震える。
- 部屋の形のバッファが大きくなったので、それを読むシェーダーはバイトコードが変わる。輪を描かない `ddgiApplyCS`・`ddgiTraceCS`・`viewModelPS`・`viewModelClothPS` は、逆アセンブルで命令が同じ（バッファの宣言の大きさだけ違う）。
- 撮影 `05zd`（真っ暗な開始地点）・`05ze`（足音の輪）・`05zf`（人影）を足した。撮影用の操作 `SceneDebugAction::StartEchoRoom`。
- 確かめたこと：Release・Debug（x64）とも警告0。撮影で、照明と懐中電灯が消え、足音の輪と人影が出ること。手の血管と黒ずみ（05zc など、ヒューズ3本の後の写真の右下）。
- 作者に確かめてもらうこと：真っ暗な部屋で、輪で部屋の形が分かるか、人影の速さ、怖さ。手の変化に気づけるか、気持ち悪すぎないか。

## 1面の時間が止まった部屋と傾く部屋（11月21日、Claude Code）

- 時間が止まった部屋（右の倉庫、x=94〜216・z=-176〜-74）：1周した後に入ると、1.4秒かけて世界の時計が止まる。止まって2秒後、プレイヤーから一番遠い隅に人影（`Stage1TimeStopFigure`）が出て、速さ13で近づく。距離11で触れられるか、照らして崩すと、時間が一気に戻り、その後は止まらない。部屋を出ると0.35秒で戻り、人影も消える。1周目に、部屋の中ほど（150, -128）の天井から水が滴り始める（止まると、水滴と波が宙で止まって見える）。
- 傾く部屋（南西の広間、x=-376〜-124・z=-328〜-184）：1周した後、入口（-160, -184）から20〜180離れるほど、最大0.19ラジアン（約11度）まで傾く。1秒に0.08ラジアンずつ近づける。光の安全地帯の下ではまっすぐに戻る。
- 世界の時計（`Application::GetWorldDeltaTime`・`SetWorldTimeScale`）を足し、止まって見せる物だけが使うようにした（`Ground`・`CeilingLight`・`HangingBulb`・`ScreenDustOverlay`・`PostProcess` の時間・呼吸する壁）。`ScreenDustOverlay` の表示時間と `PostProcess` の強さの変化は、普段の経過秒のまま。
- カメラの傾き（`Camera::SetViewRoll`）を足した。手元の懐中電灯もビュー行列から置くので、一緒に傾く。
- 撮影 `05za`（止まった部屋の水たまり）・`05zb`（止まった部屋で近づく人影。正面から照らすと崩れるので、視線を約20度ずらしている）・`05zc`（傾いた広間）を足した。
- 確かめたこと：Release・Debug（x64）とも警告0。シェーダーは変えていない（56個とも前のコミットと同じ）。
- 作者に確かめてもらうこと：止まった部屋で、止まったことに気づけるか（水滴・照明のちらつき・画面の粒）。人影の速さ（13）。傾きで酔わないか（最大約11度）。数値は `Stage1StrangeRooms.cpp` と `Stage1EventSettings.h` の先頭。

## 赤い水に呑まれる視界（11月21日、Claude Code）

- ループ廊下の赤い水に追いつかれたとき、ただ暗くなるだけだったのを、画面の下から波打つ赤い水面が上がって視界が水に呑まれる表示にした。
- 流れ：追いつかれてから0.8秒で水面が上がりきる（`Stage1CorridorFlood::GetSubmerge`）→ 1.2秒までに真っ暗（`GetBlackout`）→ 開始地点へ戻して明るくする。
- 画面効果：b0（`TimeBuffer`）の最後に `float4 submerge` を足した（`FullScreenQuad.h` の static_assert・`postProcessBuffer.hlsli`・`FullScreenQuad::Draw` の引数の3か所）。`crtOverlayPS.hlsl` の水に呑まれる層：2つの波の水面の線、線より下の揺らいだ景色を赤く染めて深いほど暗くする、列ごとに速さの違う泡、線の光る縁。値は `crtOverlayPS.hlsl` の `SUBMERGE_*`。
- 確かめたこと：Release・Debug（x64）とも警告0。b0 を読むほかの3つ（`bloomCompositePS`・`exposurePS`・`volumetricFlashlightPS`）は、逆アセンブルで命令が同じ（バッファが大きくなった分だけ違う）。撮影 `05y`（水面が上がってくる）・`05z`（水の中に沈んだ）を足し、泡が行と列にそろって見えないよう直した。
- 作者に確かめてもらうこと：実際に追いつかれたときの速さ（0.8秒）と、泡の量。

## 1面のループ廊下に押し寄せる赤い水（11月21日、Claude Code）

- 8番出口・P.T. などを調べて選んだ案のうち、作者が選んだ「廊下の奥から水が押し寄せる」を作った。抜いた西棟の水が廊下へ戻ってくる、という流れにしている。
- 進行は `Stage1CorridorFlood`（待機 → 前触れ1.6秒 → 押し寄せる（速さ40） → 入口で止まる4秒／追いつかれた暗転2.4秒 → 引いていく（速さ24））。始まる条件は、西棟の段階が `FindFuse` 以降で、南北の廊下の z=110〜230 にいて、`IsAmbientSoundAllowed` が true のとき。演出の間は、ほかの物音・演出を止める。
- 合図を受けて `StageScene::UpdateCorridorFlood`（`StageSceneLoop.cpp`）が、廊下の照明を消す・戻す、音（電源が落ちる音・排水口の音を水の先頭から・追いつかれたときの水しぶき）、開始地点へ戻す（x=0、z=-130、北向き）、床の浸水範囲と水の赤さを動かす。数値は `Stage1CorridorFlood.cpp` と `Stage1EventSettings.h` の先頭。
- 水の見た目：`wetFloorPS.hlsl` の浸水の分岐。赤さ（`LeakInfo.z`）が0より大きいときだけ、縁を流れるノイズで崩し、波を3倍まで荒くし、映った景色ごと赤黒くする。暗転は `StageScene::DrawScreenFades`。
- 撮影用の操作 `SceneDebugAction::StartCorridorFlood` と、撮影 `05v`（照明が消える）・`05w`（奥から押し寄せる）・`05x`（目の前まで来る）を足した。
- 確かめたこと：Release・Debug（x64）とも警告0。シェーダーは `wetFloorPS` 以外、前のコミットとバイトコードが同じ。撮影で、照明が消え、崩れた縁の赤い水が奥から近づき、足元まで来ること。
- 作者に確かめてもらうこと：実際に、西棟の水を抜いてから廊下へ入り、走って逃げ切れるか（速さ40が合っているか）、追いつかれたときの暗転とやり直しの場所。水の音の大きさ。水の厚みが薄く見えるなら、水面の高さか、先頭の泡を足す。

## 1面の施設案内図を外した（11月21日、Claude Code）

- 作者の希望で、配電盤の横の施設案内図（`Stage1FacilityMap`）を外した。作る処理（`Stage1Layout.cpp`）、持っていた変数（`Stage1Layout.h` の `facilityMap`）、1周目に扉の消えた図へ替える処理（`StageSceneLoop.cpp`）、配置ファイルの place 行を消した。
- 画像2枚（`stage1_facility_map.png`・`stage1_facility_map_loop.png`）と作るスクリプト（`generate-facility-map.ps1`）は、`docs/retired-code/facility-map/` へ移した（`git mv`）。
- 印刷物の描き方（`SetPrintedSurface`・`printedSurfacePS.hlsl`）は、暗証番号の部屋の保管箱の掲示が使っているので残した。
- 確かめたこと：Release・Debug（x64）とも警告0。自動撮影が最後まで動き、中央ホールの配電盤のまわりに図がないこと。

## 1面の呼吸する壁を中央ホールと建物全体へ（11月21日、Claude Code）

- 懐中電灯で照らしても止まらないようにした（作者の希望）。ライトの円錐で膨らみを弱める計算を、シェーダー（`breathingWallShape.hlsli`・`breathingWallDeform.hlsli`）と当たり判定（`WallBreathing.cpp`）の両方から外した。息の音も、照らしている間に止めない。
- 呼吸する壁を3つの組に分けた（`Stage1BreathingGroup.h`、面の一覧は `Stage1EventSettings.h` の `BreathingWallFaces`）。
  - 廊下（8枚）：今までどおり、1周した後から（膨らむ量は周回ごとに4・5.5・7）。
  - 中央ホール（`Wall5`〜`Wall8`）：3周目から（5.5）。
  - 建物の外周（`Wall1`・`Wall2`・`Wall4`・`Wall4North`）：3本目のヒューズを拾った後から。このときは、どの組も7まで大きくなり、戻ってくると建物全体が息をしている。
  - 中央ホールと外周は、動き始めから面全体で息をする。組ごとの量は1秒に1ずつ目標へ近づく（`StageScene::GetBreathingGroupTarget`）。
- 撮影用の操作 `SceneDebugAction::ShowBreathingBuilding`（3周目・ヒューズ3本にする）と、撮影 `05t`・`05u`（息をする中央ホール、半周期ずらした2枚）を足した。`05s` は `05s_1面_照らしても止まらない壁` に名前を変えた。
- 名前のない数値：呼吸の処理（`WallBreathing.cpp`・`StageSceneLoop.cpp`・呼吸のシェーダー）には残っていない（残るのは smoothstep の式の 3・2 と、単位の箱の半分の 0.5）。
- 確かめたこと：Release・Debug（x64）とも警告0。シェーダーは呼吸する壁の2つ以外、前のコミットとバイトコードが同じ。撮影で、照らした所も膨らむこと、中央ホールの壁が2枚の間で動いていること。
- 作者に確かめてもらうこと：3周目に中央ホールへ戻ったときと、3本目のヒューズを拾って戻ったときの怖さと動きの大きさ。外周の長い壁（`Wall2`・`Wall4`）は、ほかの部屋にも面しているので、倉庫や西棟の入口から見ても動く。扉・照明・配電盤など壁に付いた物が一緒に動いて、操作しにくくなっていないか。

## 1面の呼吸する壁の暗いギザギザ（11月21日、Claude Code）

- 症状：膨らんだ所だけが格子に沿ったギザギザの形で暗くなり、懐中電灯の光の輪も、平らに止まった所だけが明るく切り取られて見えた。
- 原因は影ではなく、部屋の角の暗がり（`roomOcclusion.hlsli` の `GetNearestWallDistance`）。自分が乗っている壁を「距離ほぼ0」で見分けて数えないが、膨らんだ所は自分の壁の箱から数単位離れるため、「すぐ近くの別の壁」と取り違えて強く暗くしていた（懐中電灯にも `FLASHLIGHT_ROOM_OCCLUSION` の割合で掛かる）。
- 直したこと：呼吸する壁のピクセルシェーダー（`litTexturePS.hlsl` の `BREATHING_WALL_SURFACE` の分岐）だけ、部屋の角の暗がりを膨らむ前の位置と法線で求める。
- 影は膨らむ前の平らな面で描くように戻した。膨らみは廊下側（灯りのある側）へだけ出るので、平らな影で自分の影に入ることはない。
  - Codex の「変形した壁を影に描く」「毎フレーム影を描き直す」「影の深度の傾きの補正」は外した（`GameRendering.cpp`・`ShadowMap.h`・`flashlightShadow.hlsli` は前のコミットと同じに戻した）。
  - 使わなくなった `breathingWallShadowVS.hlsl`・`breathingWallPointShadowVS.hlsl` と `BreathShadowPosition` は `docs/retired-code/shader/` へ移した。
- 確かめたこと：Release・Debug（x64）とも警告0。自動撮影の `05r`・`05s` で、ギザギザの暗がりが消え、光の輪がなめらかに暗くなること。シェーダーは `breathingWallVS`・`breathingWallPS` 以外、前のコミットとバイトコードが同じ。
- 作者に確かめてもらうこと：3周目（面全体が呼吸する）でも暗いギザギザが出ないか。裸電球の近くで、膨らんだ壁の影に違和感がないか。

## 1面の呼吸する壁の影の遅れと自己遮蔽（Codex）

- 呼吸する壁が懐中電灯の影を落とす範囲にある間は、前のフレームのシャドウマップを使い回さない。カリングの境界球には壁が膨らむ最大距離を足す。
- `flashlightShadow.hlsli` は呼吸する壁の描画だけ、影のUVに沿った面の深度の傾きを求める。遮蔽物の探索と半影をぼかす点ごとに、傾いた壁の深度を補正してから比較する。同じ壁を遮蔽物と誤判定する縞やちらつきを抑える。
- Release・Debug（x64）は警告0・エラー0。呼吸する壁のピクセルシェーダーは FXC でコンパイル済み。既存の X4000 警告は残る。通常壁のバイトコードは前後で一致。実プレイとGPU負荷は未確認。
- 実プレイで確かめる所。3周目にライトを点けたまま立ち止まり、壁が膨らむときに動きと影がずれないか、斜めから照らしたときに縞が出ないか、中・低の効果設定でも違和感が減ったかを比べる。

## 1面の不規則な呼吸と設置物・影の追従（Codex）

- 3周目から廊下全体に不規則な波が走る。位相の変化は `breathingWallShape.hlsli`。手形は元の面に貼り付いたまま動き、扉・上枠・照明・端末・壁の文字・付近の小物は `StageSceneLoop.cpp` が元の位置に壁の変位を足して動かす。扉の通過判定は移動後の位置を参照する。
- 懐中電灯と裸電球のシャドウマップに変形後の壁を描く。共通の頂点処理は `breathingWallDeform.hlsli`。灯りの位置は既存の点光源収集が器具の現在位置から求める。
- Release・Debug（x64）は警告0・エラー0。呼吸する壁と2種類の影の頂点シェーダーを FXC の vs_5_0 でコンパイル済み。設置物は取り付け点を基準に移動する剛体。実プレイでの見え方は未確認。
- 実プレイで確かめる所。3周目で扉と上枠、端末や案内灯が波に合わせて動くか、暗証番号の扉や最後の扉を開閉・通過できるか、壁にライトを向けたときの影のずれやちらつきが残っていないか。

## 1面の呼吸する壁で手形・扉・照明が埋もれる問題（Codex）

- 手形や継ぎ目は、変形前の位置と法線で場所を計算する。照明・影には変形後の面を使う。対象は `breathingWallVS.hlsl` と `breathingWallPS.hlsl`。
- 扉の開閉範囲、案内灯、天井灯、壁の文字と端末の範囲を現在の配置から求め、壁の膨らみと当たり判定を同じ範囲で抑える。配置を読み直した後も取り付け部を計算し直す。
- Release・Debug（x64）は警告0・エラー0。FXCで呼吸する壁の頂点・ピクセルシェーダーをコンパイルし、通常の壁・扉・印刷物・外壁のバイトコードが変更前と一致することを確認した。ピクセルシェーダーでは以前から出る X4000 の警告が残る。実プレイは未確認。
- 実プレイで確かめる所。3周目の南北・東西区間で、膨らんでいる間に手形がずれないか、暗証番号の扉を開けたときに板が隠れないか、案内灯や出口近くの天井灯が見えるか、固定部分と膨らむ部分の境目を歩けるか。

## 1面の3周目から面全体が呼吸するように調整（Codex）

- 廊下の最後の扉を2回抜けて3周目に入ると、廊下を向く8枚が同じ周期で、つなぎ目を除いた広い範囲で膨らむ。境目の固定幅は14から4になり、面の中の小さな波も残る。切り替えは `Stage1EventSettings.h`、変位の値は `breathingWallShape.hlsli`。
- Release・Debug（x64）は警告0・エラー0。頂点シェーダーも FXC でコンパイルした。最大変位でも東西区間の幅は17.1、プレイヤーの直径は8。実プレイは未確認。
- 2周目と3周目で壁の動く範囲を比べる。3周目の東西区間で壁へ寄り、膨らんだときの押し戻しと、照らすと平らになった分だけ寄れるかを確認する。

## 1面の呼吸する壁の範囲と当たり判定（11月20日、Codex）

- 南北・東西の廊下で内側を向く8枚に増やした。対象・膨らむ量・息の距離は Stage1EventSettings.h。息はプレイヤー側を向く面のうち、照らされていない近い面から一度だけ鳴る。
- WallBreathing.cpp と breathingWallVS.hlsl が breathingWallShape.hlsli の変位式を使う。衝突時は描画メッシュと同じ対角線で変位を補間し、胴体の横3点・高さ3点を調べて廊下側へ押し戻す。ライトの円錐はワールド空間で両方に同じ値を渡す。最も狭い東西区間は、両側が最大まで膨らんでも幅11.5で、プレイヤーの直径8より広い。
- 実プレイで確かめる所。1周後に南北・東西の両区間で、左右の壁が膨らむか、消灯して膨らんだ面に寄ると手前で止まるか、点灯して近くを照らすと平らになった分だけ寄れるか。扉の周辺と曲がり角で引っかかりがないか。
- Release・Debug（x64）は警告0・エラー0。変更した頂点シェーダーは FXC の vs_5_0 で検証。実プレイでの見え方、押し戻しの感触、影と反射の見え方は未確認。


## 長いファイルの分割（11月20日、Claude Code）

- 1000行を超えていたファイルを、役割ごとに分けた。中身は移しただけで、処理は変えていない（元の行が新しいファイルのどこかに全部あるかを、スクリプトで確かめた）。
  - `StageSceneEvents.cpp`（1881行）→ `StageSceneEvents.cpp`（進行）・`StageSceneLoop.cpp`（ループ廊下）・`StageSceneScares.cpp`（驚かせる演出）と、値の `Stage1EventSettings.h`
  - `Stage2SceneHorror.cpp`（1806行）→ `Stage2SceneHorror.cpp`（恐怖の進行）・`Stage2SceneAnomalies.cpp`（異変）と、値の `Stage2HorrorSettings.h`
  - `HudScreens.cpp`（1782行）→ `HudTitle.cpp`・`HudMenus.cpp`・`HudScreens.cpp` と、共通の `HudText.h`（`Hud.cpp` にあった `CountDisplayedCharacters` の重複もここへまとめた）
  - `CaptureMode.cpp`（1638行）→ 道順のデータを `CaptureTours.cpp`・`CaptureTours.h` へ（`CaptureMode.cpp` は1360行）
  - `litTexturePS.hlsl`（1210行）→ `wallSurface.hlsli` を分け、631行。`wetFloorPS.hlsl`（1123行）→ `floorAgeing.hlsli`・`puddleReflection.hlsli`・`waterDrips.hlsli` を分け、787行
- 前のコミットで足した `breathingWallVS.hlsl` を、プロジェクトのファイル一覧に入れ忘れていたので足した（ビルドの後のシェーダーのコンパイルは、フォルダの中を全部見るので動いていた）。
- 確かめたこと：Release・Debug（x64）とも警告0。シェーダー55個のバイトコードが、分ける前のコミットと全部同じ。自動撮影が最後まで動くこと。
- 残っている長い所：`litTexturePS.hlsl` と `wetFloorPS.hlsl` の `main` は、それぞれ約430行・約500行（画素ごとの計算を順に書いているため、今回は分けていない）。

## 1面の呼吸する壁（11月20日、Claude Code）

- ループ廊下を1周した後、東の区間の南の壁（配置ファイルの `LoopWall3` の +z の面）が、4.6秒ごとに息をするように膨らむ。膨らむ量は1周目4・2周目5.5・3周目以降7（急に動き出さないよう、1秒に1ずつ近づける）。
- 懐中電灯の円錐の中の頂点は動かさない（照らすと止まる）。息を吐き始めるたびに、壁の一番近い所から息の音（`SOUND_CUE_BREATH` を低く）。90より遠いときと、壁を照らしているときは鳴らさない。
- 仕組み：`Wall::EnableBreathing` で1面を格子に分け、`breathingWallVS.hlsl` で押し出す。b9 に時間・量・面の向き・縁の幅・カメラの位置を入れている（本描画と深度プリパスの両方）。影と当たり判定は箱のまま。配置を読み直したら `SetupBreathingWall` で探し直す。数値は `StageSceneEvents.cpp` の先頭と `breathingWallVS.hlsl` の先頭。
- 自動撮影に `05r_1面_息をする壁`・`05s_1面_照らした所だけ止まる壁` を足した（どちらも膨らみ切った時刻）。
- 確かめたこと：Release・Debug（x64）とも警告0。シェーダーは新しい `breathingWallVS` 以外、前のコミットとバイトコードが同じ。撮影で、壁が数か所で手前へ膨らみ、照らした所だけ平らなこと。
- **作者に確かめてもらうこと：** 実際に遊んで、動いている様子（撮影は止まった1枚なので、動きの気持ち悪さは遊ばないと分からない）と息の音の大きさ。膨らみが大きいと、壁に近づいたときに膨らみの中へ入り込んで見えることがある（当たり判定は元の壁のため）。

## 1面の振り返ると伸びる廊下（11月20日、Claude Code）

- ループ廊下を1周した後、南北の廊下（x=±40、z=90〜232）で南のドアの方を向くと、4.5秒かけて廊下が伸びて見える。目を離すと7秒かけて戻る。伸び方は1周目1.6倍・2周目2倍・3周目以降2.5倍。ほかの演出の最中（`IsAmbientSoundAllowed` が false）は伸ばさない。
- 仕組み：`Camera::SetWorldStretchZ` で、ビュー行列の前に「カメラの位置を中心に z 方向へ拡大する行列」をかけている。見え方だけが変わり、当たり判定・光・音の位置は元のまま。`IsSphereVisible` も伸ばした後の位置で判定する（端の小物が消えないように）。シーンの始めと終わりで1に戻している。
- 伸び始めに、南の方から扉のきしみを低くした音・小さな画面の脈打ち・振動。数値は `Stage1CorridorStretch.cpp` と `StageSceneEvents.cpp` の先頭。
- 自動撮影に `05p_1面_振り返ったループ廊下`・`05q_1面_見つめている間に伸びた廊下` を足した。
- 確かめたこと：Release・Debug（x64）とも警告0。撮影で、伸びた後の廊下が約1.6倍に見え、壁・天井・照明・手が崩れていないこと。
- **作者に確かめてもらうこと：** 実際に遊んで、1周した後に南北の廊下で振り返る。伸びる速さ・量が怖さとして合っているか。歩いて戻るとき、伸びた分が縮んでいく見え方が気にならないか。

## 提出前の見直し：3面の選択肢・名前の統一・長い関数の分割（11月20日、Claude Code）

- タイトルの選択肢から試作中の3面を外した（`TitleStageChoices.h`）。数字キーは `1`〜`3` だけになる。3面は開発用の `--stage3` と、2面のクリア後の階段から入れる（2面の出口の先はそのまま）。
- ファイル名を `Input.*`・`Sound.*`・`Utility.*`・`AssimpParse.*` にそろえた（`git mv` で名前を変え、インデックスに入っている。コミットはしていない）。名前空間 `utility` → `Utility`、`utf8_to_wide_winapi` → `Utf8ToWide`。`main.cpp`・`main.h` は入口のファイルなので小文字のまま。
- 150行を超えていた14の関数を、同じクラスの小さな関数へ切り出した。処理の順番・乱数を引く回数・知らせの文章は変えていない。
  - 1面：`SelectStage1Objective`（状況・知らせ・演出・ヒント・電力後・普段の目的）、`StageScene::Draw`、`StageScene::AdvanceCorridorLoop`
  - 2面：`Stage2Scene::AdvanceLoop`、`UpdateNoiseThreat`、`UpdateSignalPuzzle`、`Draw`
  - 森：`ForestGrass::PlantBlades`（生やさない所の格子は `FootprintGrid`、区画の並べ替えは `BuildChunks`）
  - 共通：`Hud::Draw`・`Hud::DrawTitle`、`CeilingLight::Update`、`ShadowMan::Update`、`PropLayoutFile::Load`（1行の命令ごとの `Parse*Line`）、`PropLayoutEditor::Draw`（Debug版だけ）
  - 残した長い関数：`Stage3Scene::Update`（3面は今回の対象外）と、140〜151行の初期化・計測の関数（`PostProcess::Init` など）。
- Codex の未コミットの作業（上の「1面の消灯時の異変と保管箱の掲示」）も、同じビルドで確かめた。
- 確かめたこと：Release・Debug（x64）ともに警告0・エラー0。シェーダーのバイトコードは、Codex が変えた `flashlightRevealPS` 以外は前のコミットと同じ。改行の混在なし。

## 1面の消灯時の異変と保管箱の掲示（11月20日、Codex）

- 1周目を終えた後、電力復旧前に北の突き当たりでライトを消すと、壁に別の文字が浮かぶ。視線を約0.45秒合わせると、既存の天井裏の足音と小さな画面効果が一度だけ起きる。リザルトの既読数には含めない。
- 暗証番号の部屋を先に開けた場合に向けて、箱の奥の壁に「ヒューズ２本回収・廊下２周後」と印刷した掲示を置いた。西棟と暗証番号の部屋の3本目の取得条件は共通のまま。画像は `tools/generate-wall-writings.ps1` で生成する。Unity から旧版の配置を書き出す場合は、`Stage1DarkCorridorWriting` と `Stage1KeypadFuseCaseSign` の `place` 行を引き継ぐ。

- Release・Debug（x64）ともに警告0・エラー0。Releaseの機能撮影では同じ場所で点灯・消灯・再点灯を比べ、文字の切り替えと保管箱の掲示を確認。自動撮影は無音のため足音の聞こえ方、通常操作で条件を満たしてヒューズを拾うまでの確認、GPUの比較計測は未実施。

## 音・保存・配置ファイルの堅牢化（11月18日、Codex）

- 効果音：位置付きの音の16枠が埋まったら、再生を始めたのが一番古い枠を使う。X3DAudio を使えないときも同じ枠で管理する。シーンの切り替え（`Game::ChangeScene`）で `Sound::StopAll` を呼び、前のシーンの効果音と環境音を止めてから新しい音を始める（以前は位置付きの音と、名前を挙げた環境音4つだけを止めていた）。
- 保存：`Utility::WriteTextAtomically` で隣の一時ファイルへ書き終えてから差し替える（設定・ベスト記録・配置ファイル）。ベスト記録は `GameState::CompleteRun(recordEligible)` で、1面から通したプレイだけ。自動撮影・計測では更新しない。
- 配置ファイル：配置エディター（F1）に保存していない編集がある間は、ファイルの自動の読み直しを待つ（F5 や Reload なら読み直す）。保存の前に、編集を始めたときの内容（`PropLayout::SourceLines`）と今のファイルが同じかを確かめる。読み直しで別の Object と名前が重なったら、置き直さずに行番号と名前を出す（`PropLayoutFile::Reload` が false を返す）。`ObjectManager` は名前付きで作る前に名前の重なりを調べ、破棄を予約した Object は名前で見つからない。
- Unity のマップエディター：候補地点（`spot`）を、読み込んだときの行の中身で照らし合わせる。外で足された行は、シーンに読み込むまで消す対象にしない。
- 入力とウィンドウ：別のウィンドウへ切り替えたら（`Game::OnFocusLost`）、コントローラーの振動を止め、戻った最初のフレームのキーとマウスの動きを基準にする（押しっぱなし扱いや視点の跳ねを防ぐ）。ポーズ中に切り替えたときも同じ。ウィンドウの大きさの変更（`WM_SIZE` → `Renderer::ResizeWindow`）は使っていなかったので外し、Alt+Enter の全画面切り替えを止めた（`DXGI_MWA_NO_ALT_ENTER`）。
- 整理：当たり判定の `Collision.cpp/.h` はどこからも使われていなかったので `docs/retired-code/` へ移した（.vcxproj と .filters からも外した）。カメラの注視点（`SetTarget`）、`Game::AddObject`・`DeleteObject`・`DeleteAllObject`、`Sound::Resume` も外した。
- 確かめたこと（Claude Code）：Release・Debug（x64）を作り直しのビルドで警告0・エラー0。1面→2面（51枚）と森（8枚）の自動撮影が終了コード0で最後まで通り、描画の崩れはなかった。変更前の版と画素で比べてはいない。
- まだ確かめていないこと：実際に遊んで、シーンを切り替えたときに前の音が残らないか（森→1面、1面→2面、リザルト）、足音などが重なったときに音が途切れないか、Alt+Tab で戻ったときの視点とキー、設定を変えて終了・起動したときに残るか。Unity で配置ファイルを書き出したときの読み直しと、配置エディターで編集中に書き出したときの扱い。

## 点光源が壁を抜けて照らす不具合（11月16日）

- 作者が録画で「光が後ろの壁に漏れている」と見つけた。DDGI を止めた撮影でも同じ赤い光があったので、原因は DDGI ではなく点光源（天井の照明・赤い非常灯）。点光源には影の画像がなく、光の届く範囲が壁をまたぐと、壁の向こうの部屋まで照らしていた（前からあった）。
- 壁と床のシェーダーで、点光源ごとに「点と光源の間に建物の壁があるか」を部屋の形との交差で調べ、あれば光を届けない（`GetRoomLightVisibility`、roomOcclusion.hlsli）。DDGI の光線の当たった面の直接光も同じ判定にした。
- 全部の壁（32枚）を調べると、照明の多い1面で本描画が 3.5〜6ms 重くなった。光源ごとに「光の届く円に重なる壁」を CPU で印（ビット）にして t19 で渡し（`TiledLighting::SetLights`、`g_PointLightWallMasks`）、その数枚だけを調べるようにした。画像は全部を調べた版と1画素も変わらず、本描画の増加は +0.4〜1.1ms（一番重い西棟で1フレーム 10.2ms）。
- 光源が壁の箱の中にあるときだけ、その壁を数えない（`LightMountMargin`・`ROOM_LIGHT_MOUNT_MARGIN` は0）。最初は「光源のまわり2の中の壁は数えない」にしていたが、扉の横の赤いランプや南西の広間の色付きランプ（壁の面から0.5外）が、付いている壁を抜けて裏の部屋を照らしていた（作者が「まだ漏れている」と見つけた）。
- 部屋の形（`room` の付いた壁、32枚まで。1面はちょうど32枚）に入っていない壁や小物と、閉じた扉は、光をさえぎらない（扉の開いた所から隣へ光が出る）。反射・鏡・雨の点光源にはまだ入れていない。

## DDGI（壁や床で跳ね返った間接光）（11月16日）

- 審査会の指摘「グローバルイルミネーション、エヌビディア DDGI」「レイトレーシング」への対応。NVIDIA の RTXGI は DirectX 12 と DXR が前提で入れられないので、論文（Majercik ほか 2019）の方式を DirectX 11 の Compute Shader で作った（`DDGIVolume`）。
- プローブ：部屋の形（`Renderer::GetRoomOcclusion`。壁の長方形と床・天井の高さ）の範囲に、横は約1.5m 間隔（1方向に32個まで）、高さ4段で並べる。部屋の形を送り直したとき（`GetRoomOcclusionVersion` が変わったとき）に作り直す。森（部屋の形がない）では使わない。
- 1フレームの流れ：`ddgiTraceCS`（1プローブ64本の光線を部屋の形に当て、当たった面の点光源・懐中電灯の直接光（壁との影の判定つき）と、前のフレームの間接光 × 0.8 を求める）→ `ddgiIrradianceUpdateCS`・`ddgiDistanceUpdateCS`（8x8 の放射照度と 16x16 の距離の八面体マップを、ヒステリシス 0.92 で更新。縁の画素もグループ共有メモリから同じシェーダーで書く）→ `ddgiApplyCS`（縦横半分の解像度で、画面の各画素にまわり8つのプローブを、位置・向き・チェビシェフの不等式で重み付けして読む）→ 壁と床のシェーダーが `GetScreenIndirectLight`（t18）を照明に足す。
- DirectX 11 では 16bit の画像を UAV から読めないので、八面体マップは2枚ずつ用意して交互に読み書きしている。光線の向きは毎フレーム乱数で回す（自動撮影と計測では決まった種 1301）。
- 1面→2面の自動撮影で、DDGI なしより平均の明るさ +8.9%（中くらいの明るさが持ち上がる。懐中電灯を消した中央ホールは差が小さい）。間接光の強さは `SCREEN_INDIRECT_LIGHT_INTENSITY`（screenAmbientOcclusion.hlsli、今は1）で変えられる。
- 光漏れの対策（作者が遊んで「光が後ろの壁に漏れる」と見つけた）：画面に当てるとき、点と8つのプローブの間に壁があるプローブを使わないようにした（`IsWallBetween`。部屋の形との交差で直接調べる）。全部の壁を8回調べると DDGI が約2ms になったので、先にプローブの範囲に重なる壁だけをビットの印に集めて調べる。光線の当たった面の跳ね返りでは調べない（数が多く、弱い光で目立たない）。HLSL の `&&` は右側も計算するので、印が0のときに判定を呼ばないよう if を分けた（呼ぶと、範囲外の番号で配列を読むとしてシェーダーのコンパイルが失敗した）。点光源そのものも壁を抜けて照らす（前からある。影がないため）ので、作者が見た漏れがそちらなら別に直す。
- 計測モード：DDGI の時間は1面で約1.2ms、2面で約0.3ms（壁の判定を入れる前は約1.0ms・0.24ms。計測の「本描画」の区間は深度プリパス・SSAO・DDGI を含むので、その分も本描画が増えて見える）。一番重い西棟で1フレーム 9.4ms。Release・Debug（x64）とも警告0。
- 見比べ方：F1 の「DDGI indirect light (probes)」、自動撮影と計測は `--ddgi off`。
- まだのこと：遊んで、暗さが足りなくなっていないか（ホラーの暗さ）と、壁の向こうから光が漏れていないかを確かめる。小物の箱や扉には光線を当てていない（壁・床・天井だけ）。プローブが壁の中に入ったときに位置をずらす処理（論文の probe relocation）は入れていない。

## 天井の照明の接触影（11月16日）

- 審査会の指摘「影が当たっていない部分がおかしく見える」への対応。天井の照明（点光源）には、揺れる裸電球1つを除いてシャドウマップがなく、棚・机・ロッカーの足元に影がなかった。
- SSAO の Compute Shader（`ambientOcclusionCS.hlsl`）で、画素ごとに一番強く照らしている点光源を選び、その光源の方へ約80cmの光線を深度に沿って8歩たどって、物の裏に入ったら影にする（スクリーンスペース・コンタクトシャドウ）。SSAO の画像を2チャンネル（R = 環境遮蔽、G = 接触影）にし、同じぼかしで粒を消す。壁と床のシェーダーは `GetScreenContactShadow` で1回読み、点光源の光に掛ける。懐中電灯は目のそばから照らすので、この方法では影が作れない（シャドウマップがある）。
- 試したこと：最初は壁と床のシェーダーで点光源ごとに求めたが、本描画が1〜2ms重くなった（大きなシェーダーのレジスタが増えたため）。数で上限を付けるとタイル（16x16画素）の形の四角いむらが出た。卓上ライトの傘のように光源を包む器具を「さえぎる物」と見て、机の上に楕円の影が出た（光源のまわり8を調べないようにした）。光がかすめる机の面には点々の自分の影が出た（浮かせる距離・奥行きに比例した差・かすめる角度で弱める）。最初の方式は `C:\Job_application_work_horror\_保管\contact_shadow_per_light_20261116` に移した。
- 計測モード：SSAO の時間が約0.35ms 増えた（0.37→0.73ms。暗証番号の扉の前は1.14ms）。壁と床のシェーダーで読む分は 0.02〜0.07ms。自動撮影の平均の明るさは −0.1%。Release・Debug（x64）とも警告0。
- 計測の注意：何度も続けて計測すると、本描画の時間が 0.3〜0.7ms ほど上下した（ノートPCの温度）。比べるときは、同じ時間帯に続けて測った物どうしで比べる。

## 懐中電灯の光の形（11月16日）

- 審査会の指摘「懐中電灯の明るさが均一だから、よりリアルに」への対応。光の形（`GetFlashlightLensPattern`、`shader/flashlightLighting.hlsli`）は、以前は中心と外周の差が約1.2倍、輪の明暗が±3%しかなく、1で切っていたこともあって均一に見えていた。
- HDR になったので、中心の芯（ホットスポット）を周りの約2.2倍にし、芯の縁の明るい輪とすぐ外の暗い隙間、中心のごく小さな電球の影を足した。反射鏡の細かい輪は、向きでノイズを使って少しゆがめ、きれいすぎる同心円にしない。電池が弱るほど芯がぼやけて暗くなり、輪のむらがはっきりする。数値は全部名前付きの定数（`BEAM_*`）。
- 照らせる量は変えない：円錐の明るさで重みを付けた面積の平均を数値で求め（以前 0.957、新しい形 0.843）、倍率 1.135 を掛けた。1面→2面の自動撮影で平均の明るさは −0.3%、上位1%の明るさは上がった（芯が見える）。壁の文字は円錐の形だけで浮かぶので、読みやすさは変わらない。
- 計測モードで、ライトを点けたときの本描画が 0.02〜0.08ms 増えた。Release・Debug（x64）とも警告0。作者に、遊んでいるときの見え方（芯が目立ちすぎないか）を確かめてもらう（まだ）。

## マルチレベルのブルーム（11月16日）

- これまでのブルームは縦横1/4の1段だけだった。1/8・1/16・1/32 の3段を足し、1つ上の段のぼかした画像を `shader/bloomDownsampleCS.hlsl`（4x4画素をテント形の重み 1・3・3・1 で平均）で縮めては、同じ横・縦のぼかしに通している（`PostProcess::RunBloom`）。
- 合成（`bloomCompositePS.hlsl`）で4段を重ねる。重みは 0.75・0.50・0.40・0.35。最初は合計1にしたが、広い段は1画素あたりが暗く、差が最大でも 30/255 で暈がほとんど見えなかったので、光の近くのにじみを以前に近く残して広い段を上に足す形にした。横に伸びる光の筋は、これまでどおり1/4の段だけで作る。
- サンプラーが繰り返しの設定なので、小さい段を画面の端で読むと反対側の光が混ざる。端の画素の中心より外は読まないようにした。
- 1面→2面の自動撮影で、HDR だけの版より平均の明るさ +0.6%。電球や札の周りが広くやわらかくにじむ。計測モードでブルームの時間は 0.09→0.14ms。Release・Debug（x64）とも警告0。

## HDR とトーンマッピング（ACES）（11月16日）

- 審査会の指摘「HDR、ブルーム、トーンマッピング、ACES」への対応。本描画を 8bit のバックバッファではなく、16bit の浮動小数点の描き先（`Renderer::BeginHdrScene`、`R16G16B16A16_FLOAT`）へ描き、画面効果の最後に `shader/toneMapPS.hlsl` で1回だけ ACES の曲線を掛けてバックバッファへ移す。HUD とデバッグ画面は、その後にバックバッファへそのまま描く。
- 以前は壁や床のシェーダー（`ApplyFilmicHorrorGrade`）が ACES を28%だけ混ぜて1で切っていた。今は色調の処理は1を超える明るさを残し、曲線は `toneMapping.hlsli` にまとめた。黒を沈める処理は ACES の曲線の足元に任せ、2面の周回が深い分だけを残した。
- ACES を赤・緑・青に別々に掛けると、懐中電灯の暖かい光と霧の色が灰色に寄り、電球が黄緑になった。曲線の75%を輝度に掛けて色の比率を保つようにした（`ACES_HUE_PRESERVATION`）。
- 電球などの自ら光る色は0〜1の「見せたい明るさ」で決めてあるので、曲線の逆（`InverseToneMapEmission`）で HDR の値に直してから足す（`litTexturePS.hlsl`）。ブルームは HDR の明るさを使い、上限を2にした（`BLOOM_MAX_LUMINANCE`）。環境マップ（`ReflectionProbe`）も HDR の形式にした。
- 曲線に入れる前の明るさ `ACES_EXPOSURE` は 0.85。1面→2面の自動撮影51枚で、平均の明るさが元の +3.6%、中くらいの明るさ（中央値）はほぼ同じになる値（1.0 では +16%、0.71 では −13% だった）。森は +2.5%、3面（試作）は +12%。一番明るい所（電球の芯など、上位1%）は、曲線で丸まって少し暗くなる。
- 見比べ方：F1 の「Tone map: ACES (HDR) / Legacy (before HDR)」、自動撮影と計測は `--tonemap legacy`。Legacy は曲線だけ以前の物で、黒を沈める処理を外した分は戻らない。デバッグ表示の間は曲線を掛けない（色分けがずれないように）。
- 計測モード（Release、垂直同期なし）：1フレームが 0.4〜0.5ms 増えた（画面効果 0.43→0.69ms、本描画 +0.1〜0.2ms）。一番重い西棟でも 7.8ms。
- Release・Debug（x64）とも警告0。作者に、実際に遊んで暗い所の見やすさと電球の光り方を確かめてもらう（まだ）。次は、懐中電灯の配光のむら（マルチレベルのブルームは同じ日に入れた）。

## ゲーム内の技術デモの撤去（11月12日）

- ゲーム内の F2 操作と比較パネルを外した。撮影・計測時は --reflection で水面の反射方式を指定できる。
- 単独版 GraphicsTechDemo はソースの場所を確認中。更新時は、水面と鏡の共通レイ反射、扉の開閉角度、カメラを動かしたときの反射の安定性、排水後の濡れ表現を照合する。

## Debug 版を軽くした（11月12日）

- 「FPS が120で安定しない」の原因は Debug 版で遊んでいたこと。Release は垂直同期ありで全地点120fps（計測モード）。
- D3D11 のデバッグレイヤーは、起動オプション `--d3d-debug` を付けたときだけ有効（`Renderer::Init`）。描画の命令の間違いを調べるときは、Visual Studio のプロジェクトのプロパティ「デバッグ」→「コマンド引数」に `--d3d-debug` を書く。
- Debug 構成の「マイコードのみ」（Just My Code）を切った（`.vcxproj` の `SupportJustMyCode`）。ステップ実行で標準ライブラリの中にも入るようになる。
- この2つで、Debug 版も計測モード（垂直同期あり）の全10地点で120fps を保つ。歩いているとき・第3ステージの試作は測っていない。
- 試して効果がはっきりしなかったので戻した物：バックバッファを3枚にする、Debug で `inline` の関数を埋め込む（`/Ob1`）。

## 審査会の前の点検（11月12日）

- Release・Debug とも警告0。計測モード（Release・垂直同期なし）で、1面・2面の10地点は1フレーム3.8〜7.1ms、森の3地点は4.1〜5.0ms。一番重いのは西棟（ライトONで7.1ms、1%遅8.2ms）と中央ホール。120Hz の画面では余裕が小さいので、描画を足すときはこの2地点を測る。
- 自動撮影（1面→2面・森・3面）は Debug 版で最後まで動いた。
- 直した物：Alt+Tab で切り替えたときにポーズを開き、最小化の間は更新と描画を止める（切り替え後の CPU 使用が 0 になることを確かめた）。描画のデバイスが消えたときは、伝えて終了する。
- 気になるが直していない物：3面の道路の門の脇の街灯（`RoadLamp`）と通信室の天井灯は、近くで見ると色一色の箱に見える。3面は試作なので、審査会で見せるなら先に確かめる。

## 西棟のポンプの下に箱が映る（11月13日）

- 水たまりのレイ反射は、小物を囲む箱（`Wall::GetReflectionProxy`）を水面に映す。ポンプは形が箱から外れるので、ポンプの色の四角い箱が水面に浮かんで見えていた。
- 見た目のモデルが `pump`・`tank`・`debris` の物は、箱として映さないようにした（画面の中はSSR、外は環境マップが本物の形を映す）。自動撮影のポンプ室の画像で、箱が消えたことを確かめた。
- ほかにも、見た目が箱から外れる小物を足したら、ここに名前を足す。

## SSR が一度も当たっていなかった不具合（11月13日）

- 「ポンプが水面に映っていない」という指摘から調べると、**水たまりと2面の鏡の SSR が、どこでも何にも当たっていなかった**。
  原因は、深度からビュー空間の奥行きを戻す式が右手系の式（z = -[3][2] / (深度 + [2][2])）だったこと。このゲームのカメラは左手系（`XMMatrixLookAtLH`・`XMMatrixPerspectiveFovLH`）なので、奥行きがずれていた。
  画面の外を映す仕組み（部屋の形・小物の箱・環境マップ）だけで映っていた。
- `rayReflection.hlsli` の `TraceScreenSpaceReflection` を、射影行列の [2][3]（前方の符号）を使う、どちらの手系でも正しい式に直した（今の深度・二分探索・当たった位置の復元・前のフレームの深度。`ScreenSpaceReflection::FinishFrame` は [2][3] も渡す）。
- SSR が当たった所は、本物の色を主にし（混ぜる割合 0.48→0.85）、「近くの縦の面」として映り込みを強めた（`wetFloorPS.hlsl` の `TraceRayReflection`）。
- 確かめたこと：値を色で塗って SSR が当たることを確認。自動撮影で、西棟の柱・排水バルブと配管・ポンプの配管が水面に逆さまに映るようになった。水面と鏡の人影は変わらない。計測モードのライトONのフレーム時間は、全10地点で直す前と同じ（±0.2ms以内）。
- 試したが戻した物：ポンプを5つの箱に分けて映す（丸い胴が四角く映り、ポンプの下に台があるように見えた）。
- ポンプの映り込みは、懐中電灯が水面を強く照らす場所なので控えめ。遊んで見え方を確かめる。

## 審査会の指摘（11月14日）と、暗証番号の部屋のヒューズの不具合

- 指摘：ホラー・驚き・ハラハラ感が少ない／ガイドなしで分かるように／画面効果の追加（HDR・ブルーム・ACES トーンマッピング）／懐中電灯の明るさが均一（よりリアルに）／影が当たっていない所がおかしい／GI（DDGI）・レイトレーシング／足音の反響／ライトを消したときだけ見える物・角度で見える物・マップ自体がギミック／1面の長い廊下にポイントライト（不思議さと視線誘導）／1面に全力／ジャンプスケアも少し／追いかけられる場面／開くドアが貫通する違和感。
- 不具合（直した）：暗証番号の部屋を1・2周目に開けるとヒューズがなく、3本目の段階まで出ないので遊ぶ人が戸惑う。
  - ループの意味をなくさないよう、ヒューズが出る時期（3本目の段階）は変えていない。先に取れると、ループで2本目・3本目が出る流れと食い違うため。
  - 先に開けたときは、置き場所に空の箱（配置ファイルの `PropKeypadFuseCase`）があり、近づくと「ヒューズの箱は空だ。誰かが持ち去ったらしい」と出る（`StageScene::UpdateThirdFuseRoutes`）。
  - 3本目の段階になった瞬間に、部屋の方から箱に物を置く音（配管を叩く音を低く）と小さな画面の乱れを出し、進む先の照明（新しい行き先 `Stage1RouteLight::KeypadRoom`：中央の廊下の CeilingLight4・5）と目的の表示「暗証番号の部屋の箱に、何かが戻っている」で知らせる。
  - 確認：一時的なコード（確認後に削除）で、扉を開けた扱いにして部屋の中に立たせ、空の箱と知らせ、3本目の段階の後に箱の上へヒューズが出ることを撮った。自動撮影は前と同じ（差は最大3）。
  - まだ確かめていないこと：実際に1面を遊んで、1・2周目に暗証番号を解いてから、2周した後に部屋へ戻る流れ。

## 60fpsの上限と、反射を細かくした（11月14日）

- ノートPCでファンが全開になるので、描く速さの上限を約60fpsにした（`Renderer::GetPresentInterval`。画面の速さ ÷ 60 を四捨五入した回数だけ垂直同期を待つ。120Hzで60fps、144Hzで72fps）。
- 空いたGPUの時間で反射を細かくした：環境マップ 128→256画素（`ReflectionProbe::FaceSize`。シェーダーの段の数 `PBR_ENVIRONMENT_MIP_COUNT`・`RAY_ENVIRONMENT_MIP_COUNT` を9に）、水たまりのSSR 32歩・1.14倍→48歩・1.10倍、詰める回数 5→7（`SSR_REFINE_STEPS`）、SSRで映す範囲 105〜155→160〜230、壁の鏡のSSR 20歩・1.22倍→32歩・1.14倍。
- 計測モード（垂直同期なし）で、前（11月13日）と比べて1フレーム +0.04〜0.53ms。一番重い西棟で7.33ms。自動撮影は51枚とも最後まで撮れた。
- 見た目の変化は控えめ（遠くの柱や壁が水面に映るようになり、画面の外の映り込みが細かくなった）。床の近くの霧が映り込みを白く覆っているので、もっとはっきり映したいなら、次は霧の掛け方を見直す。
- マジックナンバーの整理（ゲームの進行から始めた）：
  - 階段の動き：`Player::MakeExitClimb`（1面・2面の出口の階段）と `Player::MakeArrivalClimb`（2面・3面の始まり）にまとめ、値は `Player::ExitClimb*`・`Arrival*`。
  - 2面：`Stage2SceneConstants.h` に、周回の回数 `Stage2FinalLoopCount`（4ファイル21か所の「3」）、扉を抜けたとみなす z `Stage2LoopDoorPassZ`、最後の停電を始める z、ヒントの秒数、知らせの秒数（短い2.4・普段2.8・長い3.0・大事な3.2）、非常用充電器と記録の回収の値。
  - 1面：`StageScene.cpp` の先頭に、ヒント・知らせの秒数、充電器の電池、電池が少ないとみなす量、電力が戻った後の移り変わりの秒数など。
  - 3面：`Stage3Scene.cpp` の先頭に、場所（通信室・観測区画・送信小屋・道路を `AreaXZ` で）、時間、監視映像の大きさとカメラ、罰と音量。
  - 値は変えていない（数を名前に置き換えただけ）。画面効果の見た目の調整の式（`0.20f + loopRate * 0.34f` など）と、色・HUD の位置・撮影の道順の表は、名前を付けても読みやすくならないので、そのままにした。
  - 確認：自動撮影（1面→2面）は51枚中34枚が完全に同じ。違った画像は、同じ版を2回撮っても13枚が変わるような、撮るたびに揺れる場面（2面の足跡・人影・追跡など）だった。3面は20枚中18枚が同じで、残り2枚も目に見える差はなかった。
  - 2面の異変：`Stage2SceneConstants.h` に床と足もとの高さ（`Stage2FloorY`・`Stage2FootY`）、入口の z、偽の扉の位置（2つのファイルで同じ値を使っていた）。`Stage2SceneHorror.cpp` の先頭に、偽の扉・壁の傷の文字・血の手形・鏡・肖像画の「見ている」判定の距離と向き、最後の追跡の速さと捕まった回数による手加減、見えない影の歩幅と濡れた足跡。`Stage2ScenePuzzles.cpp` の先頭に、足音の影（出る危険度・出る位置・速さ・捕まる距離）、時計の判定、信号盤の間に背後から来る影（段階と間違いの数による距離と速さ）。
  - 確認：同じ版を2回撮って毎回同じになる38枚のうち、34枚は完全に同じ、3枚は目に見える差なし、1枚（2面の濡れた足跡）は撮るたびに足跡の数が変わる画像だった。
  - 1面のイベント：`StageSceneEvents.cpp` の先頭に、入口・左の倉庫・開始地点のドア（叩く音と取っ手が揺れる周回、叩く間隔）・ヒューズの後の影・出口の前兆・心拍・懐中電灯で照らしたかの判定・書類保管室の影の値。電力の復旧のときの照明の点き方の時間（`SetEmergencyLight` の秒数）は、照明ごとの段取りの表なので、そのままにした。
  - 確認：1面→2面の撮影51枚中35枚が完全に同じ、15枚は目に見える差がほぼなし（0.03%以下）、残る1枚（2面の濡れた足跡）は撮るたびに変わる画像。2面の「近づいてくる影だけの人影」は、前の版どうしでも23〜93%変わる。
  - 演出の強さと長さ（11月18日）：上の整理で「そのままにした」演出の値（照明の明滅・画面の脈打ち・振動・音の高さと音量、照明の番号、非常灯の周期のずらし、近さに合わせた画面効果の式の係数）にも名前を付けた。組で使う値は `EventFeedback.h` の `FlickerSpec`・`PulseSpec`・`RumbleSpec`・`SoundSpec` にまとめ、`EventFeedback::Flicker`・`HorrorPulse`・`BloomPulse`・`Rumble` で渡す。対象は `StageSceneEvents.cpp`・`Stage2SceneHorror.cpp`・`Stage2ScenePuzzles.cpp`・`ForestScene.cpp`・`Game.cpp`。値は変えていない（前後で数の値の一覧を比べて確認）。`Stage2ScenePuzzles.cpp` の周回の振動は、名前が逆（フレーム数に Strength、強さに Seconds）だったので直した。残りは `HudScreens.cpp`（HUD の色と位置）、`CaptureMode.cpp`（撮影の道順の表）と、シェーダーの絵の値。まだ撮影での見た目の比べはしていない（音を出さないため）。
  - Game.h の依存（11月18日）：`Game` が値で持っていた描画のクラス（PostProcess・ShadowMap・ReflectionProbe 2つ・PointShadowMap・FigureVolumes・AmbientOcclusion・ScreenSpaceReflection・TiledLighting・GpuTimer）を、DDGIVolume・LightShafts と同じく `std::unique_ptr` にし、Game.h では前方宣言だけにした。`Game::Game()` で入れ物を作り、`Init` で中身を初期化する（初期化の順番は前と同じ）。`GetPostProcess()` などを使っていた24ファイルに、使うヘッダーの `#include` を足した。ヘッダーを1つ変えたときに作り直しになる .cpp：55個 → PostProcess.h 32個、TiledLighting.h 5個、ShadowMap.h・GpuTimer.h 6個、ほかは3個。Release と Debug を一から作り直して警告0。ゲームは起動していない（音を出さないため）。Visual Studio で使う中間フォルダーは別なので、取り込んだ後は「ソリューションのリビルド」を一度する。
  - 重複の整理（11月18日）：`MathUtility.h` を作り、ファイルごとに書いていた円周率（6か所の `Pi`・`TwoPi`、`1.5708f`・`6.2831853f` の直書き）、`SmoothStep`（3か所の自前の関数と、`t*t*(3-2t)` の直書き13か所）、距離から近さを求める `1 - clamp((d - near) / range)`（9か所）、角度を -π〜π に直す処理（2か所）をまとめた。値は同じ（`Pi` は前の 3.14159265f と同じ float の値）。違いは2つだけ：`Player.cpp` の横向きを `1.5708f` から正確な π/2 にした（差は約0.000004ラジアン）、ロッカーの中の見回しの角度の直し方を、手の揺れと同じ関数にそろえた（ちょうど ±π のときだけ結果が変わりうる）。名前のない数だった `Stage2SceneDraw.cpp` の隠れている間の危険の距離（20・80）と、`StageScene.cpp` の廊下の緊張の範囲（90・190・75・105）にも名前を付けた。
  - 長い関数の分割（11月18日）：`Game::Draw`（474行→110行。影・裸電球の影・反射・環境マップ・深度プリパス・SSAO・DDGI・光の筋・本描画など13個の関数へ。デバッグ画面の数は `DrawStats` にまとめた）、`Player::Update`（451行→109行。移動の入力・移動と押し戻し・足音・懐中電灯の電池・光線の当たり・光の組み立て・照り返し・カメラ・体の影など10個）、`Stage2Scene::Update`（461行→69行。出口の脱出・デバッグの操作・タイマー・案内・周回の進行・異変・ロッカー・充電器・記録・確認スイッチ・廊下の画面効果・扉のランプ）。中身は移しただけで順番は同じ。デバッグの「異変を出す」5つの同じ形の処理は `ForceAnomalyLoop` にまとめた。移した所の数には名前を付けた（Player の照り返し・環境光・電池の知らせ、Stage2Scene の廊下の画面効果・扉のランプ・充電器・記録・確認スイッチ）。値は変えていない（前後の数の一覧で確認）。残る長い関数：`Stage1Layout`・`Stage2Layout` の `Build`（配置の表）、`SelectStage2Objective`、`Debug::UI::Draw`、`StageScene::Update`、`Hud::AddText`、`CaptureMode` の道順、`Renderer::Init`。ゲームは起動していない（音を出さないため）。
  - 続けて分けた：`StageScene::Update`（332行→37行。タイマーとヒント・ヒューズ・充電器・各演出・出口のドア・出口の表示・画面効果）、`Debug::UI::Draw`（361行→33行。性能・場面の数・2面のイベント・デバッグ表示・プリセット・画面効果の調整。同じ形のボタン9個とプリセット4つは表にした）、`SelectStage2Objective`（365行→47行。優先順位ごとに文章を選ぶ関数へ。99種類の文章が前後で同じことを確認）。パズルの知らせの種類の番号（1〜6）に `PuzzleFeedback::FalseDoorNeedsLight` などの名前を付けた。1面の「ヒントの振動」「充電器の振動」の定数の名前が逆（フレーム数に Strength、強さに Seconds）だったので直した。残る長い関数：`Stage1Layout`・`Stage2Layout` の `Build`（配置の表）、`Hud::AddText`、`CaptureMode` の道順、`Renderer::Init`、`StageScene::UpdateRouteLights`（111行）。
  - さらに分けた：`Renderer::Init`（285行→デバイス・ビューポート・描画の状態・ブレンド・定数バッファの関数。定数バッファの番号とライトの初期値に名前）、`Hud::AddText`（中の型とドット絵を外へ出し、日本語と英数字の1文字ずつの関数へ）、`Hud::DrawResult`（評価の点数と達成の一言を関数に、行の位置・色・点数の決まりに名前、`AddCenteredText` を足した）、`CaptureMode::UpdateBeforeObjects`（310行→タイトル・時間・撮影の予約・場面の操作の表・3面の操作の表・ポーズの関数）。画面の文章と数の値は前後で同じ（行の位置は「最初の行＋間隔×番号」で同じ値）。まだ残っている：`Stage1Layout`・`Stage2Layout` の `Build`、`StageScene::UpdateRouteLights`。
  - 残りも分けた（11月19日）：`StageScene::UpdateRouteLights`（進む先の照明を選ぶ部分を `SelectRouteLight` へ）、`Stage1Layout::Build`（657行→約30行。中の小さな関数を `Stage1Builder` クラスへまとめ、プレイヤーと床・小物・西棟のバルブ・安全地帯・扉のランプと周回の目印・天井照明・ヒューズと西棟の扉・電池と録音機・脇の部屋の照明・電源の操作盤・最後と開始地点のドア・壁の文字・暗証番号の部屋・演出の影・進む先の照明の15の手順へ）、`Stage2Layout::Build`（471行→約20行。`Stage2Builder` の14の手順へ）。作る順番は前と同じ（描く順番と置き直しの登録の順番が変わらない）。天井照明・信号盤・照明の点滅のずらしは表にし、ドアの高さ・表示の色・鏡の枠の寸法・ランプの色などに名前を付けた。数の値と文字列（日本語を含む）の一覧が前後で同じことを確認し、Release と Debug を一から作り直して警告0。ゲームは起動していない（音を出さないため）。
  - 同じ日に、`MathUtility.h` の `#include` が、いくつかのファイルで1行目（説明のコメントの前）に入っていたのを直した（置きかえのスクリプトの不具合。ビルドには影響なし）。
  - 撮るたびに変わる理由：2面の異変の順番（`Stage2Scene::m_PresenceRandom`）や1面の物音・ヒューズの置き場所などが、`std::random_device` で毎回ちがう種から乱数を作っているため。→ 撮影・計測の間だけ種を決まった値にした（`Tools::CaptureMode::MakeRandomSeed(場所ごとの種)`。乱数を使う8か所：KnockingAnomaly・Stage1HiddenRoomEvent・Stage1AmbientSounds・Stage1KeypadDoor・Stage1WestWing・StageSurveillanceController・Stage2Scene・Stage1Layout のヒューズの置き場所）。同じ版を2回撮ると、51枚中44枚が完全に同じ、残り7枚も1画素あたりの差が最大4（目に見える差なし）。これからは、コードを直す前と後の撮影を画素ごとに比べれば、見た目が変わったかがはっきり分かる。種を変えると撮れる場面（異変の順番など）が変わるので、比べる元の撮影は撮り直す。
  - プレイヤー：`PlayerMovement.h` に、スタミナ切れの後に走れるようになる割合・回復を始めるまでの待ち・加速と止まり方・頭の揺れ（速さ・大きさ・左右の揺れ・戻り方）。`Player.cpp` の先頭に、足音（鳴らす速さ・間隔・左右の高さ・水の中の高さ・2面の影が反応する大きさ）、懐中電灯（照らす距離・強さ・光の形の角度・近い面で弱める量・電池が弱ったときの暗さ）、三人称のデバッグ視点、階段を上る演出の値。床の高さの -99 は、既にあった `Player::MIN_Y_POSITION` を使うようにした。確認：種を固定した撮影で51枚中45枚が前の版と完全に同じ、残りも1画素あたりの差が最大3。
  - コードに直接書いていた位置を配置ファイルへ移した（Unity のマップエディターで、大きさの箱として表示・移動できる）：
    - 1面：西棟の周りの雨漏り `Stage1Leak1〜3`、光の安全地帯の範囲 `SafeZone_CentralHall`・`SafeZone_SouthWestHall`、中央の廊下の驚かせる仕掛けの範囲（`ScareTrigger_Corridor` の size）と影の位置 `ScareTrigger_CorridorShadow`。
    - 2面：周回ごとに増える雨漏り `Stage2LoopLeak1〜3`（`Stage2Objects::loopLeaks` に読む）。
    - 雨漏り・安全地帯は、size の幅を直径として読む。水たまりが広がりきるまでの秒数は、コードに残した（雨漏りごとにずらす値のため）。
    - Debug 版の読み直し（F5・Unity の書き出し直後）で置き直されるのは、驚かせる仕掛けだけ。雨漏りと安全地帯は、ゲームを起動し直すと反映される。
    - 1面の最後のドア・開始地点のドアと通路の壁は、進行のコード（階段の判定・ドアを抜けた判定）と同じ定数（`Stage1Layout.h` の `Stage1EndDoor*`・`Stage1StartDoor*`）で置いているので、移していない。
    - 確認：Unity の一括処理（`MapLayoutBatch.Check`）で、3つの配置ファイルの読み書きが元と同じ・移動・削除が正しい。種を固定した撮影で51枚中50枚が前と完全に同じ、1枚も差は最大1。
  - 描画側と小物（ファイルの先頭の名前空間、または共通の定数）：
    - 扉（`Door.cpp`）：大きさ・開ききる角度・鍵のかかった揺れ・開始地点のドアの隙間・周回ごとの開き方の表（`OpenStyles`）。
    - 天井の照明（`CeilingLight.cpp`）：電力が戻ったときの点き方・非常灯の消え方・進む先の灯の明滅・故障した蛍光灯・点光源の範囲・白熱電球の揺れ。
    - 録音機・手と懐中電灯（`FirstPersonHands.cpp`。ばねの硬さ・揺れの大きさ・手の位置のずれ）・壁（水面に映す箱の大きさの条件）。
    - 水たまり：形の値（マスの一辺82・置く割合・楕円の半径・岸の線）を `WaterEffectSystem` の定数にまとめた（床の描画のメッシュ・足元の判定・草の判定の3か所で別々に書いていた。シェーダーの puddleMask.hlsli と同じ値）。水滴・着水・足音の波紋・画面のしぶきの値は `GroundWaterEffects.cpp` の先頭。
    - 森の草（`ForestGrass.cpp`）：小道の曲がり・群れ・葉の形・風・プレイヤーが押し分ける半径・LOD の値。
    - HUD：左下・右上の余白・ゲージの色を変える割合・電池が少ないとみなす量（`Hud.cpp`）。文字の幅の「6」（25か所）を `Hud::GlyphAdvance` にまとめた。
    - 確認：種を固定した撮影で、1面→2面は51枚すべて前と完全に同じ。3面は20枚中16枚が同じ、4枚も差は最大1。森は2回撮って8枚とも同じ（森の草は値を名前に置き換えただけ）。
  - 進行・演出のクラス：1面の物音（`Stage1AmbientSounds`。鳴らす距離・歩数・間隔）、西棟（`Stage1WestWing`。水の端・滴る音・背後で水の中を歩く音）、森の出来事（`ForestEvents`。街灯が消える・「見えない何か」の通り道）と森のシーン（稲光の条件）、影（`ShadowMan`。見られたかの判定・崩れて消える速さ）、隠し部屋（保管灯の点滅・知らせの秒数）、照らすと止まる影（初めて現れる場所）、監視カメラ（戻される位置・映像の画角）、2面の異変の小さなクラス（水たまり・鏡・見えない影・手形・時計・最後の追跡・ノック・足跡・ロッカー）。ヘッダーだけのクラスは、クラスの前に `inline constexpr` で置いた。確認：種を固定した撮影で、1面→2面は51枚中48枚、3面は20枚すべて、森は8枚中7枚が前と完全に同じ。残りも1画素あたりの差は最大4。
  - 名前を付けずに残した数：撮影の道順の表（`CaptureMode.cpp`）、HUD の各画面の文字や枠の位置（`HudScreens.cpp`。画面ごとに一度だけ使う座標）、面の演出の照明の明滅の強さ・画面の乱れ・振動・音量（関数の名前で意味が分かる、その場の調整値）、色、モデルの大きさの表、デバッグ画面、外部のライブラリ。シェーダーの係数も対象外。画面効果の見た目の式・色・照明の明滅の強さ・音量は、名前を付けずに残している。

## 2面の扉の先の階段と、3面へのつなぎ・タイトルの3面（11月14日）

- 2面の出口の扉（z=140）の先に何も置いていなかったので、扉を開けると白い空間が見えていた。1面と同じ寸法の階段室（`stage2_props.txt` の `Stage2Stair*`：扉の上の壁・左右と奥の壁・段10段・踊り場・天井・仕切り、踊り場の灯り `ExtraLight_Stage2StairLanding`）を置いた。部屋の形（room）には入れていない。
- ループの途中では、これまでどおり z=146 で廊下の始めへ戻すので、段には着かない（階段は見えるが上れない）。
- 2面のクリア：最後のループで扉を抜ける（z=146）か出口を調べると、`Stage2Scene::StartExitStairClimb` で自動で上り、3.2秒で暗くなって3面へ移る。寸法は `Stage2SceneConstants.h` の `Stage2Stair*`。
- 3面：下の段から3段上がる演出で始まる。道路に出て「通信途絶」が出てから6秒でリザルト画面へ移る（前は何も起きなかった）。
- タイトル：一番下に「3面  通信室（試作）」を足した（`4` キーでも選べる）。4つ並べても下の文字の位置が変わらないよう、枠を高さ34・間隔6にした。タイトルから選んだ3面は記録に残らない。
- 自動撮影では、2面の出口はこれまでどおりリザルト画面へ（道順の時間をずらさないため）。自動撮影は前と同じ51枚。
- 確認：一時的なコード（確認後に削除）で、扉を開けた廊下からの見え方、階段を上る演出、3面の始まりまでを撮った。タイトル画面も撮った。
- まだ確かめていないこと：実際に2面を最後まで遊んで、階段から3面へ移る流れ。3面の始まりは北の廊下の壁を向く（前と同じ向き）。

## 1面の最後のドアの先の階段と、2面の始まり（11月14日）

- 1面の最後のドア（x=196・z=255）の先は、外壁 `Wall2` まで約18しかなく、開けると壁が見えていた。外壁をドアの幅だけ開け（`Wall2` と `Wall2North` に分割。部屋の形の上限32個に収めるため、北の短い方は room なし）、外へ東に延びる階段室を置いた（`PropStair*`：段10段・踊り場・壁・3段階の天井・踊り場の灯り `ExtraLight_StairLanding`）。外壁沿いの配管と幅木は、階段の入口で切った。
- 出口の送電の後にドアを通ると、`Player::StartStairClimb` で自動で上り、`ExitTrigger` の階段の演出（`SetStairClimb`）で暗くなって3.2秒で2面へ移る。電力が戻る前はドアを開けた瞬間に開始地点へ戻るので、階段が見えるのは最後だけ。
- 2面の始まりは、下の段から3段上がってくる演出（約1.6秒。少し見上げた低い視点から目の高さを上げる）。
- 直した不具合：2面の始まりのカメラの向きを決めていなかったので、1面の最後に向いていた向きのまま始まっていた。`Stage2Scene::Init` で北向き（廊下の奥）に決めるようにした。
- 自動撮影・計測では、どちらの演出も出さない（時間で決めた道順がずれて、2面で捕まる画像になったため）。確認は、一時的なコード（確認後に削除）で、1面の最後のドアから2面の始まりまでを撮って行った。
- まだ確かめていないこと：実際に遊んで、1面の最後に送電盤を操作してからドアを通ったときの流れ。

## Unity のマップエディターで動かせない・足せない物を減らした（11月13日）

- 1面の天井照明18個は、位置が `Stage1Layout.cpp` に直接書かれていて、Unity で動かせなかった。配置ファイルへ移した（部屋の入口の4つ `Stage1LeftEntranceLight` などは名前の決まった place、残りの14個は `ExtraLight_*`）。
- 新しい `LayoutExtras`：名前が `ExtraLight_`（天井照明）・`ExtraBattery_`（電池）で始まる place を、ゲームがすべて作る（1面・2面・3面）。Unity のマップエディターでコピーして足したり、消したりできる。
- マップエディター：「3面を読み込む」を足した。種類の見分けに、名前の頭・`addCeilingFixture`・3面の `makeSwitch` を足した（ゲームと同じモデルで表示する）。
- 確かめたこと：Unity をバッチで起動し、3面の往復（元と一致）、`ExtraLight_` のコピー・削除・入口の照明の移動が配置ファイルに正しく出ること、既存の `MapLayoutBatch.Check` がすべて通ることを確認。ゲームの自動撮影で、1面の画像が前と変わらないことを確認。
- まだできないこと：扉・配電盤・端末・ヒューズなど、進行のコードが名前で探す place は、動かす・回す・大きさを変えるだけ（足す・消すはできない）。休める場所の範囲、暗証番号の部屋の鍵と影の候補、目的地の矢印の先、捕まった後に戻る位置など、目に見えない「点」はまだコードの中にある。
- Unity のシーン（`MapEditor/Assets/test.unity`）は古い配置のままなので、使う前に「Map Layout/1面を読み込む」などで読み直すこと。

## 暗証番号の部屋の書類棚の迷路（11月13日）

- 部屋を書類棚4列（`PropHiddenShelf1〜4`、x=85・115・145・175、端を交互に開ける）でジグザグの通路にし、低い棚（`PropHiddenShelfLow`）で入口の通路の南の行き止まりを隠した。木箱2つも置いた。
- 鍵の候補（`Stage1HiddenRoomEvent.cpp` の `KeySpots`）を (56,52)・(130,162)・(200,168) に、保管灯をその近くの壁に、電池を (130,110) に移した。
- 影は `RoomPathGrid`（新しいヘッダー）で棚を回り込む。速さは15から18にした。足音は実際に進んだ距離で鳴らす。
- 書類保管室の影（`Stage1LightStalker`）にも同じ経路探索のコードがある。審査会の後に `RoomPathGrid` を使う形にまとめると重複が減る（今は動きを変えないよう触っていない）。
- まだ確かめていないこと：実際に閉じ込められて遊んだときの難しさ（影の速さ18・最初に出るまで22秒）。3本目のヒューズ（196,150）を取りに来るときも、この迷路を通る。
- Unity のマップエディターのシーンには、この棚がまだ無い。書き出す前に「Map Layout/1面を読み込む」で読み直すこと。

## 「ひとつめ」と2周目の文字の重なり（11月13日）

- 暗証番号の手がかり「ひとつめ」（`Stage1KeypadClueLabel1`）が、開始地点の東の壁（x=88）で、2周目に浮かぶ文字（`Stage1WritingLap2`）と重なっていた。11月7日に仕切りの倉庫の側（x=92・向き90）へ移していたが、11月9日のコミットで元の位置に戻っていた。
- `stage1_props.txt` を倉庫の側へ戻し、理由をコメントに書いた。撮影で、倉庫の西の壁に出ることを確かめた。
- **Unity のマップエディターのシーン（`MapEditor/Assets/test.unity`）には、まだ重なる古い位置が残っている。** Unity から書き出す前に「Map Layout/1面を読み込む」で読み直すこと（読み直さずに書き出すと、また重なる位置に戻る）。

## exe が2か所にできる（11月13日）

- Visual Studio（`Job_application_work_horror.slnx`）でビルドすると `x64\<構成>\`（リポジトリ直下）に、`.vcxproj` だけを MSBuild でビルドすると（`make-release.ps1`・計測や撮影のビルド）`Job_application_work_horror\x64\<構成>\` に exe ができる。
- 片方だけビルドすると、もう片方は古いまま残る。11月13日、Visual Studio 側の Release が11月10日のまま（F2 の技術デモを外す前）で、「Release だと F2 で技術デモが開く」ように見えた。ソリューションから Release をビルドし直して解決した。
- 遊んで確かめるときは、どちらの exe を起動しているかを確かめる。配布版は `release\SignalLost_<日付>` の新しい方を使う（F2 が残っている古い版 `SignalLost_20261110_1540` とその zip は、`C:\Job_application_work_horror\_保管\release_old\` へ移した）。

## ソリューションエクスプローラーのフォルダー分け（11月13日）

- `.vcxproj.filters` だけを書き換え、表示用のフォルダーを役割ごとに分け直した（実際のファイルの場所は動かしていない）。
- `.cpp` は `ソース ファイル`、`.h` は `ヘッダー ファイル` の下の、同じ名前のフォルダーに入れる：Core / Rendering（Effects）/ Camera / World（Water）/ Gameplay / Collision / Ui / Audio / Asset / Tools（撮影・計測・デバッグ画面・配置エディター）/ Scene（Common・Forest・Stage1・Stage2・Stage3）/ ThirdParty（ImGui）。シェーダーは `リソース ファイル\Shader` の下の Include / Vertex / Pixel / Compute。
- 直したこと：`Warld` → `World`、`\` が抜けて別のフォルダーになっていた `ソース ファイルRendering`、どこにも入っていなかったファイル（CaptureMode など）と、フィルターに載っていなかったシェーダー2つ（`surveillanceFeedPS.hlsl`・`tiledLightCullingCS.hlsl`）。
- 新しいファイルを足したら、このどれかに入れる。

## 森の水たまりの雨の輪を遠くまで（11月13日）

- 森だけ、波を計算する範囲を一辺192から576（768x768マス）へ広げた（`ForestScene::BuildWorld` → `Ground::SetRippleArea`）。少し離れた水たまりにも雨の輪が出る。
- 離れた雨粒の輪を大きく強く（`Ground::AddRainRipples`）、床のシェーダーで離れた輪の光り方を強めた（`wetFloorPS.hlsl` の `farRippleBoost`。1面・2面の遠くの輪にも少し効く）。
- 森の「水たまりの波」のGPU時間は0.18→0.29ms。撮影の静止画では輪が控えめにしか写らないので、実際に歩いて、遠くの水たまりで輪が見えるかと、強すぎないかを確かめる。

## 予定

- 11月14日：審査会（プレイ動画 MP4 と作品概要の PDF を提出済みの版で見せる）。新しい機能の追加は11月10日まで（作者が1日延ばした）。その後は通しプレイと不具合直しを優先する。
- 1月末：完成版（遊びの磨き込みと、描画の発展）。

## 今の状態（11月9日の作業の後）

- **ゲームの流れ**：タイトルの1つ目「1面　森から研究所へ」→ 外の森（`ForestScene`）を歩く → 研究所の玄関（`LabEntrance`）を調べる → 目的の画面（`IntroScene` を目的の画面から）→ 1面。
  玄関を調べた後は完全に暗転し、黒い背景に目的と操作を出す。以前は背景用の森をもう一度作って扉を映し、導入用のノイズでちらついていた。玄関を調べる処理を自動撮影から呼び、暗転の終わりと目的画面の最初のフレームが同じ黒い画像になり、その後に目的と1面が表示されることを確かめた。確認用の処理を外した版は Release・Debug（x64）とも警告0・エラー0で、森の撮影と、再実行した1面から2面の撮影が終了コード0で最後まで通った。
  タイトルの3つ目「1面　森を飛ばして始める」は、受信記録から全部見せる導入（`IntroScene`）から1面へ。
- **無線の文章**：`Job_application_work_horror/StoryText.h` に書いた行の数だけ流れる（森の字幕 `ForestRadio`、導入 `IntroScene` とも、行の数と長さから自動で時刻と場所を決める）。
- **雨**：11月10日に、以前より弱い雨（`ForestScene.h` の `RainStrength` = 0.35。1 が以前の強い雨）にして戻した。強さを変えると、雨粒・しぶきの数、落ちる速さ、水たまりの輪、雨音の大きさがまとめて変わる。`RainEnabled` を `false` にすると止まる。
- **LOD の範囲**：11月10日に少し広げた。森の草は `ForestGrass.cpp` の `NearDistance` 140・`MiddleDistance` 280・`FadeStart`〜`FadeEnd` 330〜410（以前は 110・220・260〜330）。水たまりのメッシュは `Ground.cpp` の `NearWaterDistance` 170・`MiddleWaterDistance` 340（以前は 130・280）。
  計測モード（RTX 3050、1920x1080、ライトON）で、森の3地点のフレーム時間は約0.1〜0.23ms増えた（例：開始地点の小道 4.79→4.96ms）。1面・2面の地点は、測るたびの揺れ（±0.1ms）の中でほぼ同じ。
- **水たまりの雨の輪**：近づかないと出なかったのを直した（`Ground::AddRainRipples` の雨粒を落とす範囲を48から、波の計算の範囲全体の約94へ広げ、輪の強さは雨の強さで下げない）。撮影の画像では水たまりが霧に隠れて輪を見分けられなかったので、実際に歩いて確かめる。
- **外の森と導入のポーズ**：森で ESC を押すとゲームは止まるのにメニューが描かれず、終了できなかったのを直した（`ForestScene::Draw` に `Hud::DrawPause`）。導入（受信記録・目的の画面）でも ESC でメニューが開く。実際に森と導入で ESC → 終了・タイトルへ戻る・やり直すを確かめる。終了の確認（「終了しますか？」）が文字化けしていたのも直した（`Application.cpp` の `MessageBoxA` を `MessageBoxW` に）。
- **ビルドを速くした**：`/MP`（.cpp の並列コンパイル）、Release の `/LTCG:INCREMENTAL`、シェーダーの事前コンパイルを「自分と #include しているファイルが新しい物だけ・並列」に（`RendererResources.cpp`）。Release で、Renderer.h を変えたとき 357秒 → 69秒、fastNoise.hlsli を変えたとき 79秒 → 29秒。起動時に .cso が作り直されないことも確かめた。さらに速くするなら、プリコンパイル済みヘッダー（pch）を入れる（全 .cpp の先頭に1行足す大きめの変更）。
- **配布用のフォルダ**：`Job_application_work_horror\tools\make-release.ps1` で、Release のビルドから `release\SignalLost_<日付_時刻>\` と zip（約28MB）まで作る。遊ぶ人向けの説明と素材の一覧の元は `distribution\`。公開する前に `【要確認】`（作者名・連絡先・リポジトリの URL・効果音の配布元・出どころの記録がない効果音9つ・外部のモデルや画像の有無）を埋めて作り直す。公開は審査会（11月14日）の後、学校の決まりを確かめてから。リポジトリを公開するなら、効果音の素材そのものを公開リポジトリに置いてよいか（再配布の禁止）と、過去のコミットに入っているメールアドレスも確かめる。
- **提出用のソースファイル**（11月19日）：`Job_application_work_horror\tools\make-source-package.ps1` で、前回の提出物と同じ形（`通信途絶_ソースファイル/SignalLost_source/`）のフォルダと zip を `release\source_<日付_時刻>\` に作る。前回の提出物のソースの zip（約87MB、展開して約319MB）には、ビルドで作られる物（`x64\Debug` の .obj、`cache`、`shader\*.cso`、`.vcxproj.user`）が入り、`README.md`・`docs`・`MapEditor` が入っていなかった。今回は git が管理しているファイルだけを集めた（660個、zip 約69MB）。展開した zip で Release をビルドし、警告0で通ることを確かめた。`CLAUDE.md` も入るので、提出物に入れたくなければ外す。
- **マジックナンバーの一括整理（11月19日、途中で Codex へ引き継ぎ）**：C++ の進行・演出・材質・モデルの形の値に名前を付けた（約60ファイル）。演出の強さと長さは `EventFeedback` の組、画面効果の普段の値は `Effect::PostProcess::Default*`、章のカード・始まりの暗転・捕まったときの暗さ・無線の文字の乱れは `Hud` の定数、信号盤の色は `Stage2SignalDiffuse`・`Stage2SignalEmission`、天井照明の標準の大きさは `CeilingLight::StandardSize`、扉の開く角度は `Door::FullOpenAngle`、隠し部屋の広さは `Stage1HiddenRoomEvent::RoomMinX` などにまとめた（何か所にも書いていた値は1か所に）。`HudScreens.cpp` は全画面を、画面ごとの名前空間（`TitleLayout`・`FeedLayout`・`ChapterCardLayout`・`GuideLayout`・`Stage2StatusLayout`・`KeypadLayout`・`HidingLayout`・`QuietRecoveryLayout`・`PauseLayout`・`SignalTextLayout`・`IntroLayout`・`RadioLayout`）の定数に置き換えた。値は変えていない（ファイルごとに前後の数の値の一覧を比べた。消えた値は、共通の定数へ移した物か、「×2」「最初の行＋間隔×番号」で同じ値になる物だけ）。ゲームは起動していない（音を出さないため）。**まだ：** `Hud.cpp`（約110個）とシェーダー（約4,400個。多いのは litTexturePS・wetFloorPS・crtOverlayPS と、肖像画・扉・木の皮・岩・時計の絵を描く部品）。`struct` の既定値やデータの表（撮影の道順・置き場所の候補）は名前が付いているので残した。Git Bash の `sed -i` は CRLF を LF に変えるので、使った後は CRLF に戻すこと。
- **Codex による続き** `Hud.cpp` の目的・照準・記録・ヒューズ・電池・スタミナ・操作案内の位置と色、ボタンの線幅、暗転の描画しきい値を用途別の定数にした。右上に出る記録と電池の知らせは高さと文字サイズを共通化した。ドット絵フォントのビット列と UTF-8 のビット操作は仕様に沿ったデータとして維持した。
  - 描画では、`litTexturePS.hlsl` と `wetFloorPS.hlsl` が参照する高さの霧の係数を `horrorGrade.hlsli`、懐中電灯の距離減衰の係数を `flashlightLighting.hlsli` に置いた。`horrorMist.hlsli` は周回、光の色、散乱の係数を命名した。`puddleMask.hlsli` と `fastNoise.hlsli` は、`GroundWaterEffects.cpp` と `WaterEffectSystem.h` の対応値を相互にコメントで示した。
  - `bloomCompositePS.hlsl`・`crtOverlayPS.hlsl`・`volumetricFlashlightPS.hlsl` でブルーム、CRT の走査線・水滴・信号ずれ、光の筋の調整値を命名した。CRT は `fastNoise.hlsli` の同じハッシュ式を使う。`rayReflection.hlsli`・`mirrorPS.hlsl`・`pbrLighting.hlsli` では環境反射の重み、鏡の色と光のにじみ、GGX と Schlick の係数を命名した。
  - `facadeSurface.hlsli`・`barkSurface.hlsli`・`rockSurface.hlsli` では汚れや素材に応じた粗さを、`portraitPainting.hlsli`・`clockFace.hlsli`・`doorPainting.hlsli`・`horrorMarks.hlsli` では額縁・光る目・時計の針・部屋番号・細かい傷の一部を命名した。絵柄を直接組み立てる座標や字形データは、その場に置く方が形を読み取りやすいため残した。シェーダー内の係数の全件整理は継続。
  - 変更したソース23ファイルの小数を `HEAD` と照合した。ファイルから消えた値は `litTexturePS.hlsl`（0.000018、21、35、150）、`wetFloorPS.hlsl`（0.000018、0.055、0.32、21、35、150）、`crtOverlayPS.hlsl`（0.1031、33.33）で、それぞれ共通の霧・距離減衰・乱数の定義へ移した。FXC の SM 5.0 では、エントリーポイントがある53本の DXBC が変更前後で一致した。既存の X4000 は前後同件数。Release・Debug（x64）はローカル検証時にだけ `/Z7` を指定し、ビルド後のシェーダー事前コンパイルを含めて両方とも MSBuild の警告・エラー0件。全変更ファイルの CRLF とシェーダーの BOM なしを確認し、ゲーム本編は起動していない。
  - **候補一覧からの追加整理** `common.hlsl` に天井照明の配光境界をまとめ、`litTexturePS.hlsl`・`wetFloorPS.hlsl`・`viewModel.hlsli` で共有した。`wetFloorPS.hlsl` では床判定を1回にまとめ、水面SSRのぼけとヒット高さを2経路で共有した。排水後の水と湿り、遠くの波紋、`litTexturePS.hlsl` の継ぎ目・ひび・水位線の値も命名した。
  - `horrorGrade.hlsli` は彩度、色調、周回の霧、`crtOverlayPS.hlsl` はノイズ、画面の歪みと色ずれ、`mirrorPS.hlsl` は銀の剥がれと埃、`bloomCompositePS.hlsl` はレンズの汚れを整理した。
  - `Stage1WallWritings.cpp` の方向判定、`CaptureMode.cpp` の補間間隔の下限、`HudScreens.cpp` の表示位置と監視ランプの点滅、`MapLayoutEditor.cs` の yaw 書き出ししきい値と配置マーカーの表示値に名前を付けた。
  - 変更した12ソースの小数集合を前後で比較した。`viewModel.hlsli` にあった配光境界 0.04 と 0.72 が `common.hlsl` に移った。細かいノイズの係数、材質の模様、座標・色の配列には確認候補が残っている。
  - Release・Debug（x64）は検証時だけ /Z7 を指定してビルドし、両方とも MSBuild の警告・エラー0件。Unity のランタイム・Editor の C# アセンブリは、現在のソースを Unity 付属の Roslyn でコンパイルした。光の筋のしきい値を抽出すると床シェーダーの最適化で浮動小数点の丸め差が1件出たため、その変更は元に戻した。最終版は FXC の SM 5.0 で53本の DXBC が変更前と一致した。ゲーム本編と Unity Editor は起動していない。
  - **床・壁・CRTの追加整理** `litTexturePS.hlsl` では壁の染み、埃、雨だれと水の筋のノイズを、`wetFloorPS.hlsl` では床版、ひび、引きずり跡、壁際の埃と水滴の波紋を調整する値を命名した。水滴の乱数は `GroundWaterEffects.cpp` と HLSL の対応する係数を双方のコメントに記録した。
  - `crtOverlayPS.hlsl` はレンズの水滴の発生、落下、伸び、画面を裂く帯の設定を命名した。画面内外に重複していた走査線・周辺減光・粒状ノイズの定数14件を共通の定義にした。
  - 床材と `lightShaftSegment.hlsli` の光の筋の境界は、FXC が同じリテラルで最適化するようプリプロセッサで展開した。後者は前回、型付き定数へ移すと床シェーダーの別の箇所に丸め差が出たため保留していた値。
  - 5ソースの小数値を変更前後で照合し、値の増減がないことを確認した。影響を受けるシェーダー14本の SM 5.0 バイトコードは FXC で変更前後が一致。Release・Debug（x64）は検証時にだけ /Z7 を指定し、シェーダー事前コンパイルまで通過した。MSBuild の警告・エラーは共に0件。ゲーム本編は起動していない。
  - **照明・反射・露出の追加整理** `autoExposureCS.hlsl` の測定の重みと数値の下限、`bloomExtractCS.hlsl` の縮小時の重み、`horrorMist.hlsli` の霧の積分とノイズを命名した。ACES の曲線係数は既存の定義を使う。
  - `flashlightLighting.hlsli` の環境光、懐中電灯の中心・外周・レンズのむら、`flashlightShadow.hlsli` の PCSS、`pointShadow.hlsli` の点光源の影を整理した。`volumetricFlashlightPS.hlsl` は人影による光の遮りと埃・煙の値に名前を付けた。
  - `rayReflection.hlsli` の壁や床の反射像と照明のにじみ、`mirrorPS.hlsl` のわずかな歪み、`waterCaustics.hlsli` の水面光の網目と浸水範囲の境界を定数化した。複数のシェーダーが読む係数の一部は FXC に元のリテラルを渡すため、コンパイル前に展開する。
  - `Camera.cpp` は主視点の最遠距離を射影とカリングで共有し、カリングの余裕に名前を付けた。`InteractionSystem.cpp` は正面の重みと対象を保持する加点を、`FigureVolumes.cpp` はファイルの識別子・版・形式を定義にまとめた。
  - 13ソースの数値を変更前後で照合した。影響を受けるシェーダー21本は、FXC の SM 5.0 で変更前後のバイトコードが一致した。Release・Debug（x64）は検証時にだけ /Z7 を指定し、シェーダーの事前コンパイルまで両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。未整理の細かい調整値の確認は継続。
  - **草・雨・波とSSAOの追加整理** `grassCS.hlsl` は風、踏み跡の回復、草の減衰を、`grassVS.hlsl` は足元の高さ、見下ろしたときの曲げ、遠景で幅をカメラへ寄せる値を命名した。`grassPS.hlsl` は葉の光沢とLOD表示の値を定義し、距離減衰と霧は壁・床が使う既存定数を参照する。
  - `rainPS.hlsl` の雨粒としぶき、前方散乱と遠方の霧、`waterRippleCS.hlsl` の岸のマスク、計算範囲の端での減衰と波高上限を命名した。
  - `ambientOcclusionCS.hlsl` は標本の回転と遠方の効果、`ambientOcclusionBlurCS.hlsl` は深度ぼかしの窓幅と重みを命名した。`AmbientOcclusion.cpp` はリソース作成と処理の縮小率・スレッド幅を定義し、Compute Shader の設定との対応を明記した。半解像度の切り上げは同じ計算で、縮小倍率 0.5 は 1 ÷ 2 で求める。
  - 変更箇所の数値を照合し、影響を受ける7本の SM 5.0 バイトコードが FXC で変更前後に一致した。Release・Debug（x64）は検証時だけ /Z7 を指定し、両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。
  - **DDGI・SSR・足跡と水面の追加整理** `ddgiApplyCS.hlsl` の出力の縮小率とスレッド数を `DDGIVolume.cpp` の既存の値に対応づけた。`screenAmbientOcclusion.hlsli` では、SSAO と間接光の読み取りで本描画の画素を変換する倍率を命名した。
  - `rayReflection.hlsli` の光線を始める距離、射影・交差・表示のしきい値、`roomOcclusion.hlsli` の壁際・天井際の暗さ、`figureShadow.hlsli` のぼけ幅、影の濃さと判定の範囲を命名した。
  - `wetFootprints.hlsli` の輪郭・靴底・足指・乾き方と、`wetFloorPS.hlsl` の濡れた足跡、水面の光沢、油膜・波による荒さの値を命名した。描画の演算へ元と同じリテラルを渡すため、コンパイル前に展開する定義を使った。
  - 変更した7ソースの小数値を前後で照合し、影響する18本の SM 5.0 バイトコードが FXC で一致した。Release・Debug（x64）は検証時だけ /Z7 を指定してビルドし、両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。
  - **外壁・樹皮・岩と濡れの追加整理** `facadeSurface.hlsli` は型枠の大きさと継ぎ目、くぼみ、水切り・屋上からの雨だれ、白華の分布を命名した。`barkSurface.hlsli` は樹皮の縦溝と木の繊維、剥がれ、苔・地衣類の分布を整理した。
  - `rockSurface.hlsli` は岩の縞、ひび、鉱物の反射点、苔と地衣類を別々に調整する値を定義した。`forestWetness.hlsli` は雨で濡れやすい面とひび、水の筋、流れる粒、吸水による暗さを命名した。
  - `pbrLighting.hlsli` は従来の光沢指数を粗さへ変換する範囲、風化した面の粗さ、濡れた面の粗さを命名した。共有する材質シェーダーは、FXC の最適化へ同じリテラルを渡すため、コンパイル前に展開する定義を使った。
  - 5ソースで168個の値を命名し、数値を変更前後で照合した。影響するシェーダー11本の SM 5.0 バイトコードは FXC で一致した。Release・Debug（x64）は検証時だけ /Z7 を指定し、両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。
  - **肖像画・時計・扉と異変の跡の追加整理** `portraitPainting.hlsli` は顔の陰影、まぶたの開き方と視線、白目・虹彩・瞳の色、筆跡と絵の具の剥がれを命名した。`clockFace.hlsli` は木枠、真鍮の縁、文字盤の染み、分と時の目盛り、針と軸の色を定義した。
  - `doorPainting.hlsli` は木目と節、塗装の暗さ、剥がれの輪郭と露出した木地を、`horrorMarks.hlsli` は手形・傷・垂れ跡の出現範囲と、数・幅・長さ・濃さを命名した。元の数値をコンパイラに渡すため、共有 HLSL の名前はコンパイル前に展開する定義を使った。
  - 4ソースで139個の値を命名し、小数値を変更前後で照合した。影響する8本の SM 5.0 バイトコードは FXC で一致した。Release・Debug（x64）は検証時だけ /Z7 を指定し、両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。
  - **入力・進行・画面効果の追加整理** `input.cpp` は正側のスティックレンジをデッドゾーンでも共有し、`PlayerMovement.h` は微小入力のしきい値を命名し、歩行揺れが戻る基準FPSを既存値に統一した。`MirrorSelf.cpp` は歩行速度の比較に使う標本数を取得位置と除算で共有した。
  - `ResultScene.cpp` の入力を待つ時間、`StageSceneDraw.cpp` の階段を上るときの暗転、`Stage1HiddenRoomEvent.cpp` の配管音の高さ・ピッチ・音量、`ShadowMan.cpp` の画面の衝撃、`ForestRain.cpp` の雨量による落下速度を命名した。
  - `surveillanceFeedPS.hlsl` の監視映像の明るさと色、`flashlightRevealPS.hlsl` の文字の現れ方、`exposurePS.hlsl` の暗部補正を命名し、`skyBackdropPS.hlsl` の高さの霧は地面や草と同じ定義を参照するようにした。共有箇所は元の数値のまま展開する。
  - 12ソースで定義を56件追加した。小数値の照合で直接記述から消えた数値は、鏡の標本数を整数の定義から使用したものと、空の霧で既存定義を参照したもの。シェーダー4本の SM 5.0 バイトコードは FXC で前後一致した。Release・Debug（x64）は検証時だけ /Z7 を指定し、両方とも MSBuild の警告・エラー0件。ゲーム本編は起動していない。
- **Codex の分の確かめと、シェーダーの続き（11月19日、Claude Code）**：Codex のコミット（`e3f2cfd`）を確かめた。ビルドは警告0、`main` を入口にするシェーダー44本のバイトコードは前後で一致。ただし、値がたまたま同じ別の意味の定数を使い回した所が3か所あったので直した（肖像画の襟の色に目の動きの定数 `PORTRAIT_EYE_LOWER_OPEN_TRAVEL`・`PORTRAIT_EYE_CLOSED_CURVATURE`、体と顔の縁のぼかしに目の縁の `PORTRAIT_EYE_EDGE_SOFTNESS`、床の湿りの楕円の中心に水が引く境界のぼかしの距離 `DRAIN_WATER_EDGE_BLEND_DISTANCE`）。C++ と C# には使い回しはなかった。
  - 続けて、`litTexturePS.hlsl`（手形・壁と天井の古さ・水の筋・溶ける演出・材質の濡れ・柱の根元の湿り・点光源）、`wetFloorPS.hlsl`（床の古さ・水面の人影・反射・水たまり・雨漏り・柱の脇の水・波・濡れた色・光沢）、`crtOverlayPS.hlsl`（粒・流れる帯・埃・水滴・裂け目・信号の乱れ・恐怖で狭まる視界・映画のような色分け）、`portraitPainting.hlsli`・`facadeSurface.hlsli`・`barkSurface.hlsli`・`rockSurface.hlsli`・`doorPainting.hlsli`・`clockFace.hlsli`（絵と材質の形・色・粗さ・濡れ・凹凸）の値に名前を付けた。直すたびに、HEAD と今のシェーダーを fxc（SM 5.0、/O3）でコンパイルして44本のバイトコードが一致することを確かめた。`wetFloorPS.hlsl` は型付きの定数にすると最適化が変わるので `#define` にした（理由はファイルに書いた）。Release・Debug（x64）は警告0。
  - その後、残りのシェーダーにもすべて名前を付けた（`pbrLighting`・`horrorMarks`・`figureShadow`・`figureVolume`・`signalPanelPS`・`ambientOcclusionCS`・`viewModel*`・`mirrorPS`・`rayReflection`・`flashlightShadow`・`shadowDissolvePS`・`rain*`・`grass*`・`wetFootprints`・光の筋・`waterCaustics`・ブルーム・露出など）。何か所にも書いていた値は1か所にまとめた：デバッグ表示の番号（`DEBUG_VIEW_NORMAL` など）と明るさを揃えた表示の値（`FULLBRIGHT_*`）は `common.hlsl`、光の筋の値（霧のむら・器具のそばで薄める距離・明るさの抑え方）は `lightShaftSegment.hlsli`、霧の中の人影の影は `figureShadow.hlsli` の `UNSEEN_BODY_BOTTOM`・`UNSEEN_SHADOW_OPACITY` を使う。デバッグ表示の番号は `static const int` にすると `wetFloorPS` のバイトコードが変わったので `#define` にした（理由は `common.hlsl` に書いた）。名前を付けずに残したのは、データの表（`g_Kernel`・`g_ShadowDisk`・時計の数字の形など）、定数バッファの配列の大きさ（CPU 側と並びを合わせる物）、`x * 0.5f + 0.5f` のような決まった変換だけ。44本のバイトコードは前後で一致、Release（Rebuild）・Debug（x64）は警告0、変えたシェーダーはすべて `check-text-format.ps1` を通った。
  - C++ の残りにも名前を付けた。
    - **シェーダーの番号：** 直接書いていた所を、ファイルごとの `〜Slot` 定数にした（`RendererState.cpp` の b7・b11・b12・t9、`ShadowMap.cpp` の t5・s1・b8、`Ground.cpp` の b10・b13、`WaterRippleSimulation.cpp`、`FullScreenQuad.cpp` の t3、手・草・雨の b9、`ShadowMan.cpp` の b7、`Material.h` の b4）。
    - **計測・動画：** 99パーセンタイル、ミリ秒の換算、プレイ動画の 30fps、Media Foundation の時間の単位とビットレート。
    - **秒数・しきい値：** 演出の秒数（出口の予兆・偽の扉・照明の演出の通知）、明滅の最短の長さ、壁と文字のしきい値、まばたきと影の既定値、2面の照明の境目、暗証番号の桁、監視映像の解像度、撮影時のウィンドウの位置。
  - **名前を付けずに残したもの：**
    - すでに名前の付いた表：配置の座標、モデルの大きさ、信号盤の色、設定の段階の倍率、字幕の時刻。
    - メンバーの既定値。
    - 決まった係数：乱数のアルゴリズムの係数、smoothstep の式、配列の大きさ、頂点の数。
  - Release・Debug（x64）は警告0。C++ はファイルごとに値が消えていないことを比べた（`Wall.cpp` の 0.001 は `Wall.h` へ移した）。
  - Unity のマップエディター：`MapLayoutBatch.cs` の撮影用カメラと光の値（`View*`・`TopView*`・`CaptureDepthBits`）と、`MapLayoutEditor.cs` の印の大きさ（`PointMarkerScale`）に名前を付けた。値が消えていないことは比べたが、Unity でのコンパイルはまだ確かめていない（次に Unity を開いたときにコンソールにエラーが出ないかを見る）。自己確認の処理（`Check`）で配置をずらす量は、確認用のデータなのでそのままにした。
  - もう一度数え直して、見落としを直した。
    - **シェーダー：** レンズの汚れの基準、0で割らないための下限、空の霧の境目、時計の12時間、float の最大値、鏡の SSR の歩数、オン・オフの印（0 か 1）を見るしきい値 0.5（自動露出・DDGI・水たまりのマス・SSAO・コマ落ち・PBR を止める印・床の反射）。
    - **C++：** 同じ印のしきい値（`WaterEffectSystem::PuddleCellPresentThreshold`・`FrameHoldThreshold`・`DoorAxisThreshold`）、壁の文字が読める濃さ、街灯のまたたきの割合、屋根を集め直す間隔。
  - **確かめ方の見落とし：** バイトコードを比べるスクリプトは、ファイルに `main(` があるシェーダーだけを比べていた。そのため、`main` を読み込む側の9本（`barkPS`・`clockPS`・`doorPS`・`facadePS`・`portraitPS`・`printedSurfacePS`・`rockPS`・DDGI の更新2本）を比べていなかった。`common.hlsl` 以外の全53本を比べるように直し、53本すべてが HEAD と一致することを確かめた。
  - `docs/codex_prompt_magic_numbers.md`（Codex への依頼文）の作業は、これで終わった。
  - さらに C++ の整数を見直した。
    - **演出の段階を enum にした：** 脱出（`ExitTrigger::EscapePhase`）、入口（`StageScene::EntranceEventPhase`）、左の倉庫（`StorageScarePhase`）、ヒューズの見張り（`FuseWatcherState`）。後の2つは `Stage1Objective.h` にあり、目的の表示でも使う。拍の順に進む演出の「始まっていない」は `NotStarted`（-1）とした。
    - **1か所にまとめた値：** ヒューズの必要数（`Core::GameState::RequiredFuseCount`。配電盤・目的・HUD・2面へ進むときの4か所）、デバッグ表示の番号（`Renderer.h` の `ShaderDebugView`）、演出の強さの段階（`GameSettings::Low/Standard/HighEffectLevel`）、xorshift の乱数（`MathUtility::NextXorShift32`。床の雨と画面のコマ落ちで同じ式を書いていた）。
    - **ほかに名前を付けた値：** 手形の数・小物の箱の Vector4 の数、信号盤の数、傷の本数、西棟の段階、周回の番号、草の LOD、キューブマップの面の数、1画素のバイト数、蛍光灯の点き方の並び、四角形の頂点の数、雨の屋根の数、列の幅・バッファの長さ。
    - Release・Debug（x64）は警告0。数字の残りは `docs/codex_prompt_magic_numbers_2.md` に書いた。
- **2回目の依頼にある残りの値を整理（11月19日、Codex）**：
  - 1面の誘導・照明演出・充電器が参照する照明番号を Stage1Layout.h に集約。stage1_props.txt の器具名と位置、配置表、誘導順を照合した。配電盤の角灯は施設の8灯と別なので、配置側の添字に名前を付けた。
  - 撮影・計測で使う乱数の種9個を CaptureMode.h に移し、森の草の種は通常時も固定するため ForestGrass.cpp に置いた。10個の値は従来のままで重複なし。
  - DDGIVolume.cpp・TiledLighting.cpp・AmbientOcclusion.cpp・LightShafts.cpp は、DirectXに渡す配列と解除時の件数をそろえた。DDGIの追跡4枠（うち1枠は空）、適用2枠、解除6枠は既存スロットの範囲から算出する。他の件数もHLSLのレジスタと照合した。
  - HangingBulb.cpp・VoiceRecorder.cpp・Wall.cpp はメッシュの配列から要素数や終端を取得する。FlashlightWriting.cpp・FullScreenQuad.cpp・ScreenDustOverlay.cpp は四角形の頂点の役割を明示し、索引の並びを維持した。Hud.cpp のUTF-8・GDI書式、HudScreens.cpp・PropLayoutEditor.h・PropLayoutFile.cpp・LightShafts.cpp・input.h のバッファ容量にも名前を付けた。
  - Unity側は MapLayoutDocument.cs と MapLayoutEditor.cs で配置形式の列名を共有し、PropLayoutFile.cpp の読み込み順と照合した。GameModelCatalog.cs のモデル表では正規表現の項目を名前で参照し、既存29件の抽出内容が一致することを確認した。
  - C++ 28ファイル、C# 3ファイル。元の値との照合では、直書きから消えた値は共通定義への移動、スロットや配列からの算出、正規表現の項目名への置き換えに対応していた。索引表・字形データ・座標の並び・相対オフセットはそのまま。シェーダーとマップデータは変更していない。
  - Release・Debug（x64）は作業用出力先と検証時のみ /Z7 を指定し、ビルド後のシェーダー事前コンパイルを含めてどちらも警告0・エラー0。Unity付属のRoslynでマップエディターのC#を別途コンパイルし、警告0・エラー0。ゲーム本編・Unityエディターは起動していない。
- **横断確認で残っていたマジックナンバー26項目を整理（11月19日、Codex）**：
  - 描画では、キューブマップの面数、影・反射で対象を選ぶ距離、監視映像の解像度、ブルーム画像の縮小率、動画の1画素のバイト数を整理。モデルキャッシュは識別子から長さを求め、シェーダーの依存確認では #include の文字列長を使う。
  - 進行と表示では、UTF-8の継続バイト判定、Win32のキー押下の印、暗証番号の型と桁数、1面の録音・周回の目印・壁文字、2面の信号盤と周回の傷の件数を整理。上下視点の速度、足跡の濡れ、休息中の時間の上限、森の照明の乱数、扉の部品番号も命名した。
  - 水面メッシュの予約容量と雨漏りの半径、床と画面効果の乱数マスクを整理。HLSLは雨の屋根の詰め方、手形と反射用の小物の配列、タイルの側面数、時計と扉の文字の組み立てを命名した。水面と光の筋で共有する waterCausticsLayout.hlsli をVisual Studioのプロジェクトとフィルターに登録。
  - Unity側では書き出し確認も配置形式の列定義を参照し、既定の寸法と見なすしきい値とモデルの向きを合わせる90度に名前を付けた。配置データや確認用の座標値、シェーダーの字形・索引表はそのまま。
  - 変更前後の数値を照合し、直書きから消えた値は共通の定義・型への移動、切り上げ式・文字列長・配列長からの算出に対応する。変更したシェーダーはUTF-8 BOMなし／CRLF、定数バッファの配列幅はC++とHLSLで一致。Release・Debug（x64）は検証用出力先と /Z7 を指定し、両方とも警告0・エラー0。SM 5.0 の全53本で FXC /O3 のバイトコードは前後一致（FXC単体の既存警告は前後とも23件で増減なし）。Unity付属のRoslynによるC#コンパイルも警告0・エラー0。ゲーム本編・Unityエディターは起動していない。
- **横断レビューで見つけた不具合と保守項目の修正（11月19日、Codex）**：
  - Unity配置エディターは読み込み時の行を保持し、外部の追記は残すが、既存行の変更・削除を検出したら書き出しを止める。必須列と使用する指定を先に検査し、生成途中の例外では作成した配置ルートを片付ける。管理コードだけを実行して現行の配置ファイル4件、外部追記・変更・削除、不正行の行番号を確認した。
  - 変換済みモデルの件数・文字列長を残りバイト数と照合してから確保し、索引とサブセット・材質の範囲が不正なら既存のAssimp読み直しへ戻す。キャッシュの書式は変えていない。
  - 自動撮影・計測は保存先、画面の取得・表示、MP4の開始・書き込み・終了、PNG、計測表の失敗を通し、失敗時は終了コード1を返す。書き込めたフレームだけを数える。保存先を省いた計測と、既存ファイルを保存先に指定した撮影で、画面を開かず終了コード1を確認。設定・ベスト記録を保存できない場合は日本語で通知する。
  - HUDの不正なUTF-8とGDIで描けない4バイト文字を代替表示する。参照のない入力・描画APIを削除し、方向のしきい値と配置エディターの交差判定の初期値を命名した。水面と光の筋のHLSL定数バッファを共通化し、C++は重要な項目の位置もコンパイル時に照合する。
  - 雨のしぶきでは平方根と累乗の入力範囲を明示し、FXCのX3571がなくなった。影響する14本のうち雨以外の13本はDXBCが前後一致。FXCの既存のX4000は23件のまま。指摘された早期終了で未初期化の戻り値が確認できず、描画の分岐は変更していない。
  - Release・Debug（x64）は検証時だけ /Z7 を指定し、警告0・エラー0。Unity C#もコンパイルが通った。ゲーム画面、実際の動画・PNG書き出し、破損キャッシュからの実行時復帰、Unityエディター上の操作は未確認。
- **残るマジックナンバーの横断確認と修正（11月19日、Codex）**：自作C++・HLSL・Unity C#の335ファイルを確認。1面の誘導・演出・監視カメラで使う照明番号を Stage1LightNumber.h に集約し、対象なしと扉の番号を命名した。配管音・影・異変候補・時計枠の件数を表から導出し、回線盤の数と座標軸の数を明示した。
  - キューブマップの面の表と既存定数を照合し、ブレンドの全サンプル指定、草の乱数の正規化、コマ落ちの固定シード、撮影のBOMと画素のアルファ位置を整理した。DDGI、扉の羽目板、ブルームの半径を命名し、Unity側の俯瞰の角度と部位の色を読む正規表現を整理した。元の値と処理順は維持した。
  - 27ファイル変更（ソース25・Visual Studioの設定2）。Release・Debug（x64）は作業用出力先と検証時だけ /Z7 を指定し、警告0・エラー0。FXCの影響14本はDXBCが前後一致。UnityのC#はコンパイル成功、部位の色の正規表現の抽出結果65箇所は前後一致。ゲーム本編・Unityエディターは起動していない。
- **レビューで残した5件の修正（11月19日、Codex）**：
  - シェーダーキャッシュは中身とステージを確認してから使い、不正な場合は元のHLSLを再コンパイルする。キャッシュからGPU資源の作成に失敗した場合も、元のソースがあれば1回だけ再コンパイルする。事前コンパイルでは、コンパイル結果をCSOに保存できなければエラーにする。
  - Unityの一括書き出しは、相対パスを絶対パスに直して大文字小文字を無視し、同じ保存先を指すルートが2件以上あれば最初の書き出し前に止める。ベンチマークの比較PNGが保存できない場合は画像名と失敗を記録し、取れた計測値は残しつつ終了コード1を返す。
  - CSOとモデルキャッシュの書き込みは、同じフォルダに作った一意の一時ファイルを正常に閉じてから差し替える。頂点バッファは確保済みの容量を超える転送を拒否し、Map失敗時も失敗を返す。HUDと水面は当該描画を飛ばし、配電盤は進行を維持して描画側で頂点の転送を再試行する。
  - 検証：Release・Debug（x64）は作業用出力先と検証時だけ /Z7 を指定し、警告0・エラー0。小さなHLSLで空・途中まで・別ステージのCSOから復帰、正常なCSOの再利用、書き込めない保存先で終了コード1と診断を確認。UnityのC#コンパイルと、同一パス・異なるパスの判定を確認。ゲーム画面やUnityエディターは起動していないため、実機でのベンチマーク撮影、モデルキャッシュの同時生成、GPUのMap失敗時の描画は未検証。
- **設定・階段・撮影・録音で見つかった6項目を整理（11月19日、Codex）**：
  - ポーズ画面の明るさ・画面効果・視点速度・音量・解像度の上限は GameSettings を参照し、明るさと視点速度の総段階数もその上限から表示する。選択肢の表示表の要素数をコンパイル時に確認する。音量の表示用の割合と、音声に掛ける倍率は別の値として残した。
  - 階段は、入口演出の1段の寸法だけを入口側で設定し、出口側は各面の寸法と既存の速度を使う。DDGIのプローブ数の配列はXYZの軸数を共有する。定数バッファの詰め物やバイト位置は維持した。
  - 撮影の固定時間刻みとMP4の書き出しFPSは30の共通設定を使う。--effect-level と --reflection の受け付け範囲をゲーム側の設定と列挙に合わせ、従来の1〜3、0〜3を維持した。
  - ボイスレコーダーの件数と見出しの番号は録音一覧から求める。従来の録音見出し4件と一致し、配置名の件数もコンパイル時に確認する。探索中の「残された記録」の総数は別に管理する。
  - Release・Debug（x64）は作業用出力先と検証時だけ /Z7 を指定し、警告0・エラー0。撮影のFPS・時間刻み、起動オプションの1文字入力で受け付ける範囲、到着演出の段の寸法、録音の見出しを前後で照合した。HLSLは変更しておらず、ゲーム本編は起動していない。
- **CPUとシェーダーで揃える値、HUDの列挙を整理（11月19日、Codex）**
  - SSAO・ブルーム・波紋・光の筋・DDGI・草のスレッドグループ幅を shader/computeDispatchConfig.hlsli に置いた。C++ の Dispatch と HLSL の numthreads が同じ定義を参照する。SSAO・ブルームの追加縮小・DDGIの縮小率と、波紋のインパルス16件・障害物32件の定数バッファ配列幅も共有する。
  - ポーズ画面の項目の位置と選択色は PauseMenu::Item から求める。壁の文字は Stage1WallWritings::Count を表示と探索評価で使う。点光源の影・水面の反射・環境マップの描画は CubeMapGeometry::FaceCount の6面を使う。
  - 12個のシェーダー共有値、設定の6項目の順序、壁の文字4件、キューブマップ6面を変更前と照合した。FXC（SM 5.0、/O3）で変更対象10本のバイトコードは一致した。Release・Debug（x64）は検証用の出力先と /Z7 を指定し、警告0・エラー0。ゲーム画面は起動していない。
- **1面の天井を高くし、人影を大きくした（11月19日、Claude Code）**：
  - **天井：** 1面の天井を12高くした（天井の下面 y=-48.5 → -36.5、部屋の高さ 51.5 → 63.5）。2面はそのまま。
    - 配置ファイル（`stage1_props.txt`）：床から天井までの壁と柱45本を y=-68・高さ62に伸ばした。天井の板・天井沿いの配管・安全地帯の吊り電球とコード（13個）と、天井の照明の置き場所31か所を12上げた。階段の上の下がり壁は、下の端を新しい天井にそろえた。書き換えたスクリプトは使い捨て（数値の欄だけを置き換えた）。
    - コード：開始地点の裏の通路の壁を新しい高さにした（`StageRoomWallCenterY`・`StageRoomWallHeight`）。扉（高さ50）の上に、天井までの壁（まぐさ）を足した（`CreateDoorLintel`。中央の扉・西棟・暗証番号の部屋・最後の扉・開始地点の扉）。開かずの扉は壁に付いているので足していない。
    - コードの値：部屋の形の天井（`RoomOcclusionCeilingY` -36.5）、天井裏の足音の高さ（`CeilingVoidY` -32、物音と天井裏の追跡）、西棟の天井に張り付く人影（`CeilingReflectionScare::CeilingY` -37）。
    - 変えていないもの：天井から落ちる水滴（もとから天井より下の宙から落ち始める）、監視カメラの位置（壁に付いている）。
    - 天井の照明の光の届く範囲（140）は2面と共通なので変えていない。照明が12高くなった分、真下の床は約2割暗い。
  - **人影：** `ShadowMan` と森の稲光の人影（`ForestLightningFigure`）の背を約31 → 約54にした（幅は1.45倍）。プレイヤーの目の高さ（足もとから40）より14高く、見上げる大きさ。
    - **最初の直し方は効いていなかった**（作者の指摘「プレイヤーの目線より小さい」）。モデルは実際の大きさ（身長約31）で作ってある。読み込むときに `ShadowSize` で割り、描くときに同じ `ShadowSize` を掛けているので、`ShadowSize` だけを変えても見た目は変わらなかった。
    - 読み込みで割る大きさ（`ShadowModelScale` (8,16,8)）と、描く大きさの倍率（`ShadowEnlarge` (1.45,1.75,1.45)）を分けて直した。森の人影も同じ（`FigureModelScale`・`FigureEnlarge`）。
    - 見られたかを調べる胸の高さ（17 → 30）、影のまわりのゆがみの中心と半径（30・28）、森の人影が木に隠れるかを調べる高さ（30）も合わせた。
    - 動き回るときの体の半径（5）は変えていない。書類保管室の棚の迷路を通れるようにするため。
  - **作者が見つけた不具合（直した）：**
    - **扉を開けても通れなかった。** 壁の当たり判定は上から見た四角だけで高さを見ないので、扉の上に足した壁が通り道をふさいでいた。この壁は当たり判定を切った（`CreateDoorLintel`）。
    - **開いた扉に当たり判定がなかった**（もとからの作り）。開く途中は今までどおり通れる。開ききった後は、蝶番を軸に開いた位置・向きの扉板で判定するようにした（`Door::ResolveCollision`。2面の扉も同じ）。
  - Release・Debug（x64）は警告0。**ゲームは起動していないので、見え方はまだ誰も見ていない。**
  - **作者に確かめてもらうこと：**
    - 開けた扉を通れるか
    - 開いた扉板にぶつかるか
    - 壁と天井の間に隙間がないか
    - 扉の上がふさがっているか
    - 天井の照明が天井に付いて見えるか
    - 床が暗くなりすぎていないか
    - 人影が大きすぎないか、棚や天井にめり込んでいないか
    - Unity のマップエディターで1面を読み込み直すと、新しい高さになっているか
- **残像（11月19日、Claude Code）**：
  - 1面で影がすぐ近くにいるほど、少し前の画面が、少しずれて色の抜けた残像として重なる。強さは心拍と同じ影の近さ（`ComputeThreatRate`）で、0.45から強まり、0.95で最大。監視映像を見ている間は出さない。
  - **写し取り：** `PostProcess` が、残像が出ている間だけ、約0.16秒ごとに画面の写しをもう1枚（`m_EchoTexture`、同じ大きさの HDR）へコピーして止めておく。そのたびに、ずらす量（横に最大1.8%・縦に0.6%）と乱数の種を変える。消えている間は写しを捨てる。
  - **重ね方：** `crtOverlayPS.hlsl` が t1 から読み、色を75%抜いて冷たい色にし、今の画面と違う所ほど濃く重ねる（最大55%）。横の帯ごとに濃さをむらにして、古いビデオの焼き付きのように見せる。
  - 定数バッファ b0 に `echo` を足し、112→128バイトになった。同じ b0 を読むほかの3本は、命令が前と同じことを逆アセンブルで確かめた。
  - Release・Debug（x64）は警告0。**ゲームは起動していないので、見え方はまだ誰も見ていない。**
  - **作者に確かめてもらうこと：** 影に近づいて、次の3つを見る。数値はシェーダーの `ECHO_*` と `PostProcess.cpp` の `Echo*` にある。
    - 視点を動かしたときに、景色が二重にぶれて遅れて追いかけてくるか
    - 強すぎて見づらくないか、酔わないか
    - 影から離れると消えるか
- **影のまわりの空間のゆがみ（11月19日、Claude Code）**：
  - 1面で、出ている影（ヒューズの見張り・倉庫・記録・出口の前兆・隠し部屋・書類保管室の影）のうち、近い2つのまわりだけ、景色が水の中のようにゆらゆらゆがむ。
  - **シーンの側**（`StageScene::UpdatePresenceWarp`）：影の胸（足もとから17）と、そこから18だけカメラの右へずらした位置を画面へ写し、画面の上での中心と半径（0.08〜0.6）を求める。強さは近さで、18で最大、140で0。暖かい灯りの下では弱め、監視映像を見ている間は出さない。
  - **画面効果の側**（`crtOverlayPS.hlsl`）：円の中だけ、流れる2つのノイズと波で景色をずらして読み直し、ほんの少し（最大18%）暗くして重ねる。ずらす量は半径の12%まで。影がいないときは景色を読み直さないので、普段の重さは変わらない。演出の強さの設定で弱め、自動撮影と計測では出さない。
  - 定数バッファ b0（`TimeBuffer`）に `presenceWarp[2]` を足し、80→112バイトになった。同じ b0 を読むブルーム・露出・光の帯のシェーダーは、命令が前と同じことを逆アセンブルで確かめた（違いは定数バッファの大きさだけ）。
  - Release・Debug（x64）は警告0。**ゲームは起動していないので、見え方はまだ誰も見ていない。**
  - **作者に確かめてもらうこと：** 影が出たときに、次の3つを見る。数値はシェーダーの `PRESENCE_WARP_*` と `StageSceneEvents.cpp` の `PresenceWarp*` にある。
    - 影のまわりがゆがむか
    - ゆがみが強すぎて酔わないか
    - 暗闇でも影のいる所が分かるか
- **1面のヒューズを拾った瞬間を怖くした（11月19日、Claude Code）**：
  - 拾った瞬間に、次の3つが起きる（`StageScene::StartFuseScare`）。本数が多いほど強い。
    - 近くの天井の照明が停電のように一斉に消える。範囲は 90・120・160、消えている秒数は 1.2・1.8・2.4（1・2・3本目の順）。
    - 懐中電灯が激しくちらつく。秒数は 0.9・1.4・1.9。
    - 拾った瞬間に向いていた方の真後ろ（5）で、重い足音が鳴る。0・1・2歩で、0.65秒と1.05秒に鳴る。
  - 懐中電灯のちらつきは `FlashlightSystem::TriggerSputter`（`Player::SputterFlashlight`）。決まった並びで消えたり点いたりし、途中で少し長く消える。消えるたびに、電池が少ないときの「一瞬暗くなる」と同じ画面の脈打ちと振動が出る。電池は減らない。
  - 消えている秒数が過ぎると、消した照明だけを明滅させて点け直す。暖かい色の電球の安全地帯は壁の小物なので、消えない。電力が戻った後は起きない。
  - 2本目・3本目は、今までどおり影（`StartFuseWatcher`）も立つ。照明が消えている間は、懐中電灯だけで影を探すことになる。
  - Release・Debug（x64）は警告0。**ゲームは起動していないので、実際の流れはまだ誰も見ていない。**
  - **作者に確かめてもらうこと：** ヒューズを1本ずつ拾う。数値はすべて `StageSceneEvents.cpp` の `FuseScare*` にある。
    - 照明が消えて懐中電灯がちらつくか
    - 2本目・3本目で真後ろから足音が聞こえるか
    - 照明が点き直すか
    - 強すぎて影（2本目・3本目）を見失わないか
- **1面の天井裏の追跡（11月19日、Claude Code）**：
  - 電力が戻ってから25秒の後に、一度だけ起きる（`Stage1CeilingStalker`、`StageScene::UpdateCeilingStalker`）。
  - **起きる場所：** 南北に一直線に並ぶ照明（中央の廊下 CeilingLight4・中央ホール 5・北の角 8）の線から、横25の中にいるとき。向いている方へ迫るよう、背後80の天井裏から重い足音が歩き始める。背後に50以上の長さが取れないときは、取れる所まで待つ。
  - **迫り方：** 足音の速さは36（プレイヤーは歩き30、走り約50）。足音が真下を通った照明は、懐中電灯のスイッチの音を低くした「カチッ」と一緒に消える。
  - **追いつかれたとき：** 上から見て10まで近づくと、廊下の照明がすべて消え、真上で衝撃音がする。強い画面の脈打ちと振動も出す。失敗にはしない。
  - **戻り方：** 2.6秒の暗闇の後、または足音が線の端（端の照明から60先）まで行った後、2秒待つ。それから、消えた照明が0.7秒おきに明滅しながら点き直す。
  - **ほかの演出との重なり：**
    - 演出の間は、ほかの物音を鳴らさない（`IsAmbientSoundAllowed`）。近さに合わせて心拍と恐怖の画面効果を強める（`ComputeThreatRate`）。
    - 北の角の照明は、出口へ送電した後と出口の前兆の後は、そちらの演出が使う。そのため、足音では消さず、点け直しもしない。
  - Release・Debug（x64）は警告0。**ゲームは起動していないので、実際の流れはまだ誰も見ていない。**
  - **作者に確かめてもらうこと：** 電力を戻した後、中央の廊下から北へ歩く。数値はすべて `Stage1CeilingStalker.cpp` と `StageSceneEvents.cpp` の先頭にある。
    - 背後から足音が聞こえ、照明が消えていくか
    - 歩いたままだと追いつかれ、走れば逃げられるか（速さの調整は `StalkerSpeed`）
    - 追いつかれたときの驚かせ方が強すぎないか、弱すぎないか
    - 照明が全部点き直すか
- **森の稲光で浮かぶ人影（11月19日、Claude Code）**：
  - 稲光を2回にした。1回目は今までどおり、研究所を向いたときに光る。2回目は、1回目が消えてから5.5秒の後に、また研究所を向いたときに光る（玄関まで30の所まで近づいていても起きる）。
  - 光るたびに、木の間に黒い人影が立つ（`ForestLightningFigure`、1面の人影と同じモデル）。
    - 1回目は遠く（玄関までの距離の0.55、50〜120）で、音を出さない。2回目は近く（0.30、24〜55）で、低い衝撃音（`SOUND_CUE_SCARE`）と振動を出す。
    - 光っている間は、恐怖の画面効果を出す（1回目0.35、2回目0.70）。
  - 描き方は `shader/lightningFigurePS.hlsl`：体はほとんど黒で、輪郭だけを稲光の色で光らせる。光が弱まるとノイズで崩れて消える。懐中電灯で照らしても崩れない。
  - 場所の選び方：小道から横へずらした候補を順に試し、胸より高い配置物に埋まらず、目から見て木の陰にならない所を選ぶ（`ForestScene::IsFigureSpotBlocked`）。どこも塞がっていれば、最初の候補に立たせる。
  - Release・Debug（x64）は警告0。新しいシェーダーは事前コンパイルが通り、BOM なし・CRLF。**ゲームは起動していないので、見え方はまだ誰も見ていない。**
  - **作者に確かめてもらうこと：** 森を歩いて研究所を向き、次の4つを見る。数値はすべて `ForestScene.cpp` の先頭にある。
    - 人影が木の間に見えるか（輪郭の光が弱すぎないか、強すぎないか）
    - 2回目が近すぎないか
    - 人影が地面に埋まったり浮いたりしていないか
    - 音の大きさ
- **Codex の分の確かめと、最後の数値・使っていない関数（11月19日、Claude Code）**：
  - **Codex の確かめ：** `b15ac00` からの3つのコミット（`fe227ad`・`0d5c07b`・`57a9a73`）を確かめた。
    - Release・Debug（x64）は警告0。
    - シェーダー53本のバイトコードは `b15ac00` と比べて52本が一致した。違う `rainPS` は、Codex がしぶきの経過を `saturate` で0〜1に収めた直し（見た目はほぼ変わらない）。
  - **数値：** 残っていた次の数に名前を付けた。
    - 草の乱数のハッシュの係数（`ForestGrass.cpp` の `Hash21`）と、雨の PCG の係数（`rainVS.hlsl`）
    - リザルトの「今回の発見」の行の番号、導入の通信の行数（`IntroLineCount`）、保存したシェーダーを確かめるシェーダーモデルの番号（5.0）
  - **残した数（理由）：** これで、名前のない数値は残っていない。残る数は次のものだけ。
    - データの表：配置の座標、色、モデルの大きさ、設定の段階の倍率、字幕の時刻、SSAO や影の標本の点、時計とデジタル数字の形
    - メンバーの既定値
    - 決まった式：smoothstep の `3-2t`、解の公式の 4、4近傍の 4、画面を覆う三角形の 3
    - 構造の数：頂点の番号（`n + 3` など）、`Padding[3]`、xyz の `[3]`、行列の `[3]`
    - 列挙の値
  - **使っていない関数：** どこからも呼ばれていない関数を `docs/retired-code/UnusedFunctions.cpp` へ移した（消していない。プロジェクトには登録していない）。
    - `utility::wide_to_multi_winapi`・`utility::utf8_to_multi_winapi`
    - `PropModel::Merge`
    - `StaticMesh::GetTextureNames`
    - `FlashlightWriting::GetNormal`
    - `utf8_to_wide_winapi` は初期化の失敗のダイアログで使っているので残した。
    - 探し方：関数の宣言と定義の行を集め、名前がそれ以外の所に出てこないものを選んだ。同じ名前の関数が別のクラスにある場合（`Init`・`GetPosition` など）は見分けられないので、その中に使っていない物が残っている可能性はある。
  - Release・Debug（x64）は警告0。シェーダー53本は HEAD と一致。値が消えていないこと、改行が混ざっていないことを確かめた。ゲームは起動していない。
- **Claude Code作業後の数値と人影の判定を整理（11月20日、Codex）**
  - 森の稲光で候補がすべて遮られていた場合は最初の候補を保持する。森と施設の人影でモデル倍率を共通化した。書類保管室でライトを受ける位置は、視線判定と同じ足元から30へ修正した。
  - 1面の天井の下面を基準に、壁の上端と天井裏の音源を求める。従来の下面 -36.5、壁の上端 -37、音源 -32 を維持した。ヒューズ取得演出と西棟の水音は表で管理し、電池の警告は列挙で受け渡す。
  - ゆがみの配列数、DDGIのテクスチャ寸法と光線数、足跡の配列、水面の濡れ判定、反射・トーンマッピングの方式番号を C++ と HLSL で共有する。SSRの最大LODは履歴の段数から求める。
  - Unityの配置読み込みは既存の列定義を参照する。棚の生成条件と無線ノイズの確率に名前を付けた。
  - Release・Debug（x64）は検証用出力先と /Z7 を指定し、警告0・エラー0。影響するシェーダー21本は FXC /O3 のバイトコードが一致した。Unity C# のコンパイルは警告0。無線の WAV はバイト単位で一致し、棚は32条件で同じ生成パラメーターを出力した。ゲーム画面・Unity・Mayaエディターは起動していない。
- **提出前の数値定義の再確認（11月20日、Codex）**
  - 描画側は水たまり区画・水面LOD・雨漏り・手形・遮蔽の壁・デバッグ表示番号を C++ と HLSL で共有した。壁の上限はタイル照明のビット数で検査し、DDGIは外周1画素と更新用テクスチャ2枚をコード上で明示した。
  - 1面の残り1本の判定と必要周回数は目的表示・実際の進行で共有し、西棟の段階とバルブ数は西棟の定義を参照する。2面の観察周回、章の字幕数、信号盤の再試行補助の表示を実際の基準へ揃えた。
  - PNG・MP4の RGBA → BGRA 変換を共通化し、両方で不透明度と色の並びを同じように扱う。録画の上下方向は従来のまま。経路の近傍探索半径、手形の追跡開始、見えない影のすれ違い判定の解除にも用途を表す名前を付けた。
  - Release・Debug（x64）は検証用出力先と /Z7 を指定し警告0・エラー0。FXC /O3 で対象34本のバイトコードが一致した。デバッグ表示13項目の番号・順序を照合し、既知の画素でRGBA → BGRAの色順・不透明度を確認した。ゲーム画面での確認は未実施。
- **水面反射の配列・人影のバインド先・演出条件を整理（11月20日、Codex）**
  - 水面に映す小物の上限16件と1件に使う4成分ベクトル3個を renderingConfig.hlsli に集めた。C++ 側は後続の鏡のデータが配列直後に並ぶことを検査する。
  - デバッグ表示と2種類の人影が共有するピクセルシェーダーの定数バッファ枠を、C++ と HLSL で同じ番号から求める。
  - 偽の無線は台詞の配列を走査し、字幕数に追従する。森の街灯は配列から件数を求め、順番を点滅パターンの種に使う。2面の水たまりと足跡の演出開始周回にはそれぞれ名前を付けた。
  - Release・Debug（x64）は検証用出力先と /Z7 を指定し警告0・エラー0。影響するシェーダー34本の FXC /O3 バイトコードはすべて一致。無線の台詞順と街灯の点滅の種を変更前後で照合した。実プレイは未確認。
- **数値定義の全体確認（11月20日、Codex）**：描画のバインド先34項目、タイトルの表示と遷移、暗証番号・倉庫・2面の条件、材質の基準色、時計・無線、Unityの編集処理、音声生成をまとめて整理した。対象と判断理由は [数値定義の確認メモ](../内部メモ/NUMERIC_CONSTANTS_AUDIT.md)。Release・Debugは警告0・エラー0。FXCで54本のバイトコードが一致し、UnityのC#コンパイルとWAV 5本の一致も確認した。
- **撮影・計測の画面効果を整理（11月20日、Codex）**：撮影・計測では画面に出さない残像のHDRテクスチャを確保せず、コピーも予約しない。通常プレイでは残像が消えたときにコマ落ち中のコピー要求も取り消す。1面の撮影・計測では、出力しないゆがみの投影と残像の強さの通知を省く。起動引数 --debug-view は本体の表示番号を参照し、10・11・12の対応を確認した。Release・Debug（x64）は検証用出力先と /Z7 で警告0・エラー0。実プレイとGPU時間の計測は未実施。
- **日次撮影と配布ZIPの完了判定を修正（11月20日、Codex）**：日次撮影は日付の下に実行時刻のフォルダを作り、終了コード0かつ空でないMP4・PNGを確認して完了にする。配布スクリプトも起動確認に10分の上限を設け、検証に失敗したZIPは .zip.partial の名前で残す。成功時または作者が -SkipTest を指定した場合に完成名へ移す。PowerShell 5.1でプロセスを模擬し、再撮影、エラー終了、動画欠落、検証タイムアウト、-SkipTest、ZIPの完成・未完成名を確認。Release・Debug x64は検証用出力先と /Z7 で警告0、エラー0。実際のゲーム撮影と配布用exeの起動は未実施。
- **数値定義の後続確認を集約（11月20日、Codex）**：Compute Shaderのバインド先33項目、画面合成のバッファ3項目、自動露出の添字、1面の照明イベント名、WAVヘッダーを整理した。水音の切り出しでRIFF/WAVEを検証する。[数値定義の確認メモ](../内部メモ/NUMERIC_CONSTANTS_AUDIT.md) に前回からの索引と今回の変更一覧を追記した。Release・Debug x64は警告0・エラー0、FXC 54本とWAV 7本が前後一致。4系統のイベントを3種類の時間刻みで確認した。実プレイは未確認。
- **2面の信号盤の件数を統一（11月20日、Codex）**：信号盤の件数はパズル本体の定義を参照し、配置・色表・画面効果・HUDで共有する。HUDで周回数を示すときは周回の定義を使う。Release・Debug x64は検証用出力先と /Z7 で警告0・エラー0。実プレイは未確認。
- **森の研究所を高く、外壁を作り直した**：3階建て（高さ150）にし、後ろに4階分の階段の塔、3階の窓、窓の下の水切り、端の柱、屋上の空調の機械と手すり壁を足した（`forest_props.txt`）。アンテナは屋上へ上げた。外壁は `facade` の印で外壁の材質（`facadeSurface.hlsli`）。撮影で、正面と、離れて見上げた見え方を確かめた。実際に歩いて、タイトルの後ろの森・導入の映像で研究所の見え方がおかしくないか、玄関に入れるかを確かめる。雨だれの量は `facadeSurface.hlsli` の `FacadeDripStreak` の呼び出しの density（0.70・0.65）で変えられる。
- **水たまりの反射をはっきりさせた**：SSRの歩数を増やし、当たりを二分探索で詰め、映り込みを強め、よく映る所の床の霧を弱めた。反射の光線は、穏やかな水面の向きに波を3割だけ足した向きで飛ばし（`wetFloorPS.hlsl` の `reflectionNormal`）、画面の外の壁・天井にコンクリートと天井板の模様を付けた（`rayReflection.hlsli` の `GetRoomReflectionDetail`）。作者の希望で、カメラを増やす平面反射には戻さず、レイを飛ばす方式のまま直している。続けて、画面の外の物を PBR の環境マップ（t14）から部屋の形に当たった位置で読むようにし（`ReflectionParams.w` が1のとき）、前のフレームの画面の縮小画像で、映る物が離れているほどぼかすようにした（`ScreenSpaceReflection::Prepare`）。重さは測るたびの揺れの中で変わらなかった。自動撮影の縮小した画像では違いが小さかったので、実際に歩いて、真上の照明や後ろの壁が水たまりに映るか、遠くの映り込みのぼけ具合が自然かを確かめる。作者の録画で分かった「かくかく」（床を見下ろしたとき、SSR が床そのものに誤って当たり、明るい床がギザギザの塊で映って跳ねる）は、当たった所の高さで床への当たりを捨てて直した（`TraceScreenSpaceReflection` の `minHitHeight`）。録画と同じ場面（1面の配電盤のそばの床を照らしながら歩く）で、まだ跳ねないかを確かめる。ぼけが強すぎるときは `wetFloorPS.hlsl` の `1.0f / 60.0f`（距離60で1段）を小さくする。撮影で、1面の机の脚が水面にくっきり映るようになったのを確かめた。西棟だけ本描画が約0.4ms増えた。平面反射ほど全部は映らない（画面の外の物は、部屋の形と小物の箱で埋めるため）。実際に歩いて、まだ濁って見える所があれば、どこか（1面・2面・森、ライトの中か外か）を伝えてもらう。
- **雨で濡れた岩と樹皮**：`shader/forestWetness.hlsli`。雨の強さに合わせて、上を向いた面ほど暗く濡れて光沢が出て、横の面には水の筋が流れ落ちる。撮影で岩（上の面が暗くつやっと光る）と枯れ木（幹が暗く、縦の水の筋が光る）を確かめた。強さを変えるときは `forestWetness.hlsli` の数値（暗くなる量の `0.58f`、筋の数の `step(0.62f, ...)`、流れる速さの `flowSpeed`）か、`ForestRain::Update` の `0.5f + 0.5f * m_Intensity`。
- **1面の水たまりの水滴の音**：雨漏り以外の水滴（近い水たまりに落ちる最大24粒）は音を鳴らしていなかったので、70以内に落ちたものを、0.25〜0.5秒の間を空けて鳴らすようにした（`WaterEffectSystem::UpdateFallingDrops`、`m_DropSoundCooldown`）。位置付きの音の枠は16なので、多すぎると足音などが途切れる。実際に1面を歩いて、聞こえ方と、ほかの音が途切れないかを確かめる。
- **レンズのしぶき**：水たまりを踏んだときの画面の水滴を作り直した。走ったときだけ、画面の下の毎回違う位置に小さな粒が付き、景色を逆さに映しながら流れ落ちて約2.6秒で乾く。歩くだけでは付かない。撮影では一時的な処理で付け続けて見た目を確かめた（処理は消した）。実際に水たまりを走って、付く頻度と目立ち方を確かめる。
  その後の森の計測では、ブルームや画面効果など変更と関係ない段階まで約2倍になっていたため、GPU の熱で遅くなっていたと考えている（水たまりの波の段階も同じ割合）。熱が冷めた状態でもう一度測る。
  なお、1面の計測を1回目に動かしたとき、4地点目の前で結果を書かずに終わった（終了コード0）。もう一度動かすと最後まで通ったので、原因はまだ分かっていない。
- **効果音**：作者が用意した MP3 を WAV にして差し替えた（足音は研究所の中と森で別、扉のきしみ、鍵のかかった扉、水滴、西棟の排水）。一覧は README の「効果音の差し替え」。
- **Debug 版の起動**：草を植える処理を速くした。モデルの読み込み（Assimp）も、2回目の起動からは変換済みの形式を読むので、森では約0.03秒になった（下）。残りは主に D3D のデバイス作成（ドライバー、約1.5〜2秒）。

## 水たまりの反射の調整（11月11日）

- SSRは今の深度で見つけた当たりを前フレームのカメラへ投影し直し、前の深度と合う所だけ色を使う。コマ落ち演出で色を取り込まなかったフレームや場面切り替えの直後は、部屋の形から反射を求める。
- 部屋の形から求めた反射を主にし、SSRと少しずつ撮り直す環境マップは細部の補助にした。見下ろす角度の映り込みと照り返しを弱め、反射を揺らす傾きには足音や水滴で実際に広がる波を使う。
- Release・Debug（x64）は警告0・エラー0。Debugの自動撮影は1面から2面と森が終了コード0で完了した。
- 同じ道順の撮影画像を比較し、西棟の排水バルブ付近で照り返しが弱まり、床の継ぎ目と足音の波紋が見えることを確認した。水面に人影が出る演出も確認した。
- 作者の画像を受け、配電盤の隣などで画面外の扉も映るよう、扉板を開閉角度に追従する箱としてレイ反射へ渡した。近くの壁と扉の足元では、斜めからの映り込みを強めた。遠い壁や天井に近い部分は徐々に弱め、西棟の広い水面で濃い帯ができないようにした。水面で跳ね返った懐中電灯の光を反射先の照明に加え、床の白飛びを抑えた。
- 配電盤の隣を2つの位置から撮影し、反射を切った画像と比べて、水面に扉と壁の境目が出ることを確認した。確認用の撮影位置と早期終了は取り除いた。最終調整後も Release・Debug（x64）の警告・エラーは0で、Release の1面から2面と森の自動撮影は終了コード0だった。
- 実際に遊ぶときは、1面の配電盤付近や西棟で水たまりを照らし、横に歩いたり視点を振ったりして反射の輪郭の動きを確かめる。

- 水面メッシュが距離で切り替わると反射が急に変わるため、SSRと部屋の形から求める反射を、画素までの距離でそれぞれ徐々に弱めた。SSRは水面に近すぎる当たりの先にある壁や小物も探す。西棟で少し離れて戻る道順を、通常と遠距離扱いに固定した場合で撮影し、対応する3枚の画像が一致した。一時確認の処理は取り除いた。

## 壁に近づいたときの描画負荷

- 施設案内図を深度プリパスに加え、裏に隠れる壁の描画を省いた。ひび・穴・カビ・水の筋・傷は模様が出る範囲で細部を計算し、最も近い壁の距離は二乗で比べてから平方根を取る。
- RTX 4070、2560×1440、演出3、懐中電灯点灯、垂直同期なしで各180フレームを計測した。中央ホールの案内図の近くでは平均5.53から3.42ms、本描画は4.90から2.80ms。西棟の壁の近くでは平均2.98から2.75ms。計測用の地点は取り除いた。

- 案内図への接近でFPSが再び大きく落ちるとの報告を受け、印刷物をつや消し材質にした。紙面の暗がりは壁からの配置オフセットで求める。RTX 4070、2560×1440、演出3、ライト点灯で、旧・新シェーダーを同じ実行ファイルで比較した。平均は、案内図から約30で3.39→3.17ms、約10で3.51→3.23ms、端から約5で3.49→3.04ms。この固定視点の計測では報告のような大幅な低下は再現しなかった。比較用の処理は取り除いた。

## 確かめ済み（11月9日の続き）

- Release・Debug（x64）とも警告0・エラー0でビルドできる。
- 研究所の玄関の「E 研究所に入る」：一時的に撮影の道順へ玄関の手前の3か所（正面45手前・正面20手前・左斜め）を足し、
  調べる対象を選ぶ普段の処理（`InteractionSystem`）のまま、3か所とも表示が出ることを確かめた（道順は戻した）。
- 自動撮影：1面→2面（Release）と森（Release・Debug）が最後まで通り、終了コード0。見た画像に描画の崩れはなかった。
  撮影中に右上へ出る「電池を回復した」は、撮影モードが毎フレーム電池を満タンにしているためで、普段のプレイでは出ない。

## 11月9日の続きで足したもの（作者の指示）

- **モデルの読み込みを速くした**：`StaticMesh` が Assimp で変換した結果を `Job_application_work_horror/cache/model/*.mesh` に保存し、次からはそれを読む。
  Debug 版の森で、モデルの読み込みの合計が約920ミリ秒から約34ミリ秒になった。元の FBX・OBJ を書き換えると（大きさか更新日時が変わると）自動で読み直す。
  `cache/` は `.gitignore` で外している。おかしいと思ったら `cache` フォルダを別の場所へ移せば、次の起動で作り直す。
- **岩に PBR の材質**：`shader/rockSurface.hlsli`・`rockPS.hlsl`。色むら・ギザギザのひび・苔・地衣類・鉱物の粒（照らすと点々と光る）・地面際の湿り。
  見た目の強さを変えるときは `rockSurface.hlsli` の数値（ひびの `smoothstep` の幅、苔の `mossPatch`、粒の `RockGrainSpark` の 0.78 など）。
- **木・倒木・茂みに樹皮の PBR の材質**：`shader/barkSurface.hlsli`・`barkPS.hlsl`。木目に沿った縦の溝・板の横のひび・剥がれて出た灰色の地の木・苔・地衣類・根元の湿り。
  木目の向きは `Wall` がマテリアルの環境の色で渡している（木と茂みは上、倒木は長い向き）。溝の間隔は `GetBarkPlates` の `spacing`、剥がれの量は `peel` の 0.76。
- 自動撮影で道順を足して確かめるときの注意：撮影の瞬間はキーフレームの時刻より少し後なので、撮る位置の後に同じ位置の「止まる」キーフレームを置く。目の高さは地面から約40。

## 進む先の天井灯

- 1面の誘導灯を、少し長い2回の点灯に調整した。光る瞬間は普段の約1.4倍で、器具と周囲の赤い光が一緒に強くなる。最初の明滅は次の灯が選ばれてから0.35〜0.75秒後に始まる。懐中電灯を消して開始地点を固定撮影し、発光パネルと扉の赤い光が一緒に変わることを確認した。撮影用の位置とログ出力は取り除いた。

## 暗証番号の部屋の保管灯

- 閉じ込め後、奥の記録端末を調べると、壁の3灯が順に光る。続いて鍵の近くの灯が2回ずつ点滅する。鍵を拾うと灯が消え、出口が開く。位置は `stage1_props.txt` の `Stage1HiddenKeyLamp` で始まる3つの行にある。北東に鍵を置いた自動撮影で、端末を調べた後の2回の点灯と、鍵を拾うと扉が開くことを確認した。撮影用の処理は取り除いた。

## 1面の録音と嘘の無線

- 中央ホール・南西の広間・西棟・書類保管室に録音機を1台ずつ配置。調べると琥珀色の字幕で3行流れ、ランプが赤の点滅から緑の点灯に変わる。再生数はリザルトの「今回の発見」と完全探索の判定に反映する。
- 1本目のヒューズを取ると、無線が書類保管室へ誘う。入室の台詞に続き、影を0.65秒続けて照らして止まる様子を見た後、室内で字幕が空いた時点で「ライトを消せ」と言う。入口側の通路にいるときは、初回の影が棚の陰から近づく。棚の奥の物音で知らせる。4つ目の録音の後は「……聞いたのか。」に続けて「通信途絶」を表示し、嘘の無線が止まる。
- 今回の比較撮影では、ヒューズ取得済みの状態で入口側から見て、棚の端で影が止まった後に無線の指示が出ることを確認した。ヒューズ数を上書きする撮影用処理は取り除いた。
- 修正前の撮影では、西棟への切り替え中に位置を補間したため、書類保管室を1フレーム通過し、入室の台詞が西棟で先に出ていた。切り替え前後のキーフレームを同時刻にして、途中の座標を通らないようにした。
- 修正後の確認用撮影では、書類保管室で入室時の台詞（05d）と「ライトを消せ」（05e・05f）が順に出た。録音1と4を自動再生し、それぞれ琥珀色の字幕で3行流れること、録音4の後に応答と通信途絶が出ること、中央ホールの録音機のランプが緑になることを画像で確かめた。確認用の撮影位置、自動再生、ヒューズ数の上書きは取り除いた。

- 一時処理を外した最終版を Release・Debug（x64）でビルドし、どちらも警告0・エラー0。Release の `--capture`（1面→2面）と `--forest --capture` はどちらも最後まで通り、終了コード0。画像と動画はリポジトリ外の一時フォルダに出した。

## 作者に確かめてもらうこと（まだ済んでいない）

- 実際に1面を歩き、録音機4台を見つけて調べられるか、字幕の長さと読みやすさ、書類保管室への誘導から通信途絶までの流れを確かめる。

- 岩と樹皮の見え方（岩のひびの量・鉱物の粒の光り方・苔の色、樹皮の溝の深さ・剥がれの量）を、実際に歩いて懐中電灯で照らして確かめる。

- 研究所の玄関に、実際に歩いて近づいて E で入れるか（表示が出ることは上のとおり確かめた。歩いて入る操作だけ残っている）。
- 新しい効果音の音量（`Sound.h` の `m_param`）と、無線の雑音の聞こえ方。
- README の効果音の一覧に、素材のサイト名を書き足す（サイトによってはクレジットが必要）。
- 1面の配置ファイルで `Wall8_1` を消したのは、作者がわざと消したもの（確認済み）。
- 提出したアピール資料（`docs/appeal/`）の、推測で書いた項目（個人制作・進捗度の割合・1月末までの計画など）。

## 西棟の排水跡（11月11日）

- 水が奥へ引く進行に合わせ、浸水メッシュとコースティクスに使う水面の高さを下げる。手前の柱1本と周辺の床だけ、水が過ぎると湿った帯と残り水が現れる。残り水の輪郭は水たまりとして反射し、その周りの濡れた床は懐中電灯を広く弱く返す。
- 自動撮影では水の端を3段階に固定し、同じ位置から排水前・途中・後の床と柱を撮影した。比較用の処理は取り除いた。
- Release・Debug（x64）のビルドはどちらも警告0・エラー0。Release の1面から2面と森の自動撮影は、どちらも終了コード0。
- 実際にバルブを回し、立つ位置や懐中電灯の角度を変えて、排水の前後を見分けられるか確かめる。

## 3面の開発用プレビュー

- タイトルと2面の進行とは独立し、起動引数 `--stage3` から確認できる。階段踊り場から配線をたどり、中継ラック、回線盤、試験停止、主電源、手動解錠、非常口の順に進む。南側の記録室には3回線の手順があり、奥の点検通路は回線室へ続く。北側の観測区画も選べる。中継室の奥で起動し、消灯して歩き、緑の端末へ着くと通信室の裏口を開けられる。見つかったら起動盤側へ戻ると再挑戦できる。林では北と南の中継箱を調べ、独立電源の送信小屋で調査員の原本を回収または消去する。道路の門を越えると選択に応じて結末が変わる。
- 3面の確認中は、Release・Debugともに B キーまたはコントローラーの Back で電池を50ポイント回復できる。
- 確認撮影は南ルートからの原本回収が `--stage3 --capture <保存先>`、北ルートからの原本消去が `--stage3 --capture-features <保存先>`。作者の操作では、足元の配線の見つけやすさ、通信卓の映像に気づくか、足音が途切れるタイミングと雨音への切り替わりを確認する。

## 次の候補（シェーダーとゲーム性を先に）

1. 画面（レンズ）に付く雨粒：後ろの景色をゆがめて映し、流れ落ちる（雨を戻すときに）。
2. （11月12日実装）小道から研究所を見ると、一度だけ稲光で外壁と屋根の輪郭が浮かぶ。森の自動撮影で発光前・発光中・消灯後を確認した。
3. （済み）濡れた木や岩：上を向いた面ほど暗く光り、雨の筋が流れる。
4. 「難しい」という意見への対応：迷っている時間に合わせてヒント（H）を変える、ヒューズの近くで音の手がかり。
5. （済み）モデルの読み込みを、一度変換した形式で保存して速くする。
6. （済み）木・倒木・茂みにも、岩と同じ作りで樹皮の材質（縦の筋・剥がれ・苔）を付ける。
7. 斜めの枝にも筋を沿わせる（Maya のスクリプトで枝ごとの向きを頂点の値に入れて渡す）。

## 注意（今日あったこと）

- 一時的な確認の処理を「`TEMPVERIFY` を含む行を消す」方法で消したとき、同じ行にくっついていた本来の行まで消えて、Debug 版が起動時に落ちたことがあった。消した後は必ず `git diff` で確かめる。
- GitHub 側にあった11月3日のコミット（懐中電灯の凹凸の別の直し方、`Player::Update` の分割）は、手元で同じ不具合を別の方法で直していたので使わず、手元の版を残してマージした。

## 反射のレイトレーシング（12月4日・raytracing ブランチ。まだコミットしていない）

- 作業の場所：`C:\Job_application_work_horror\raytracing`（ブランチ `raytracing`）。main には入れていない。
- 入れたもの：湿った床のつや（`FLOOR_SHEEN_*`）、BVH の反射のレイトレーシング（`RayTracingScene`・`rayTracingBvh.hlsli`）、照明の映り込みを縦に伸ばす `glowStretch`。
- 確かめたこと：Debug・Release 警告0、`--capture` でレイトレあり・なし（`--raytracing off`）を比較、`--benchmark` で本描画が最大約0.9ミリ秒増えるだけ。BVH の作り直しは撮影1周で約20回、メインのスレッドは普段0.03ミリ秒（場面を読み込んだ最初だけ5〜8ミリ秒）。
- 残り：
  1. （12月5日に直した）赤い廊下のように霧が濃い所では、床のつやが弱かった。一時的に霧・流れるもや・つやの量を色で出して撮ると（TEMPVERIFY、消した）、消していたのは距離の霧より、懐中電灯の光の中で白く浮かぶ流れるもや（`ApplyHorrorMist`）だった。もやを薄める量に、つやの強さも入れた（`FLOOR_SHEEN_MIST_REDUCTION` 1.2。水たまりは前からの `PUDDLE_REFLECTION_MIST_REDUCTION`）。距離と床の近くの霧で消えたつやの明るい光も、6割を戻している（`FLOOR_SHEEN_FOG_RETAIN`）。`--capture` で、赤い廊下の床に扉の映り込みと扉の下の光が見えるようになったことを確かめた。壁の前のもやはそのまま。
  2. （12月5日に済み）動いている物も2段の BVH で毎フレーム映すようにした。止まっている物は1段目の大きな BVH、一度でも動いた物は形ごとの BLAS と毎フレームの TLAS（`RayTracingScene::UploadDynamic`・`TraceRtInstancesClosest`）。1段目に古い位置の写しが残っている間は、材質の光る色の w = 1 で隠している。`--capture` の前後比較で、止まった部屋の宙に浮いた棚が床のつやに映るようになったことを確かめた（72枚中48枚は完全に同じ、ほかは動く物のまわりだけ）。`--benchmark` で本描画は +0〜0.3ミリ秒。デバッグ画面に2段目の物の数を出している（1面で15個前後、2面で25個前後）。2段目の上限は、1フレーム64個・頂点4096個以下の物（大きなモデルを動かしても、止まるまでは映らない）。
  3. （12月5日に済み）床のつや（粗い反射）を時間方向に混ぜるようにした（`SheenHistory`）。床のシェーダーが、つやの反射の色を描き先の2枚目（半精度の画像2枚を交互に使う）にも書き、次のフレームは t27 で読む。床の位置を SSR の前のカメラで前の画面の位置へ戻し、前の値があり、前の深度が合うときだけ、光線をゆがめるノイズの位置をフレームごとにずらして（R2 数列）、前の値と 0.85 の割合で混ぜる。前の値は今の値の 0.4〜2.5倍に収め、残像を長く残さない。描き先の2枚目は床（`Ground::Draw`）を描く間だけ付ける。最初は何も書かれなかった：ブレンドの設定が描き先ごとに別（`IndependentBlendEnable`）で、2枚目の書き込みマスクが0だったので、`CreateBlendStates` で2枚目を「重ねずにそのまま書く」にした。`--capture` で、つやの映り込みが波打ったぼけからなめらかなぼけになったことを確かめた。重さは計測で差が出ない（光線の数は1本のまま）。まだ確かめていないこと：実際に遊んで、懐中電灯をすばやく振ったときの残像（撮影は道順でゆっくり動くので）。古い説明：12月5日に作り方を調べて止めた：今の床のシェーダーは反射を床の色に混ぜて書くだけなので、時間方向に混ぜるには、(a) 反射だけを別の画像へ書き、前のフレームの反射を `ScreenSpaceReflection` の前のカメラで対応づけ、まわりの画素の色の範囲で古い値を切る解決のパスを足すか、(b) 床の色全体を前の画面（t4）と混ぜるかのどちらか。(b) はまわりの画素と比べられないので、懐中電灯を動かすと光が尾を引く。やるなら (a)。
  4. 反射の中の影は入れた（12月5日。`TraceRtAny`、水たまりと鏡だけ、光源2つと懐中電灯）。同じ日に影のふちをやわらげた（`TraceRtSoftShadow`。光源を半径6、懐中電灯を半径1.5の円盤とみなし、円盤の中の向かい合う2点へ影の光線を飛ばして、遮られた割合で暗くする。2点の向きは当たった位置のハッシュで回すので、フレームでちらつかない。光線は円盤の半径の分だけ手前で止める。止めないと照明の器具そのものに当たり、鏡に映った照明の下が半分暗くなった）。`--capture` の前後比較で、1面の机の下の水たまりと2面の鏡の人影の後ろに影が出ることを確かめた。影は硬い（光源の大きさを見ていない）。床のつやにも付けるなら、重さ（中央ホールで約2ミリ秒）を下げる工夫が要る。
  5. 水たまりをレイトレ主体にした（キューブマップは BVH に当たらない光線だけ、SSR は 30%）。動く物は2段目で映るようになったので、SSR に頼る必要は前より小さい（`GetRayTracingInstance` を持たない物、たとえば人影は今も SSR と専用の描き方で映る）。
  6. （12月5日に直した）タイトルの後ろの森の BVH が、1面に入った直後の床に映っていた。`Game::ChangeScene` が BVH を作り直させていなかったため（Release で約4フレーム。BVH を作るのが遅い Debug 版ではもっと長い）。さらに、前の場面の物と同じ住所に作られた1面の物を「動いた物」と取り違え、30フレームの間、約7万個の三角形が1段目から抜けていた。`RayTracingScene::Invalidate` を足し、場面を切り替えたときに BVH と物の記録を捨てるようにした（作っている途中の前の場面の BVH は、待たずに `m_DiscardedBuilds` へ移し、できても使わない）。一時的な記録で、1面の最初のフレームから森の三角形が0になり、約10フレームで1面の BVH（27万個）が1回でそろうことを確かめた。
  7. （12月5日）波紋で反射像を揺らす量を、BVH のレイトレで映すときだけ 0.45 倍にした（`PUDDLE_REFLECTION_SLOPE_RAY_TRACED`。レイトレは輪郭がくっきりしているので、同じ量で揺らすと西棟の柱やポンプの映り込みが細かく割れていた）。影のやわらげと合わせて `--capture` で前後を比べ、西棟の水面の映り込みがまとまり、鏡の人影の後ろの影のふちがぼけることを確かめた。本描画は最大 +0.3ミリ秒（影の光線が2倍になった分）。
- 霧のスイッチ：`renderingConfig.hlsli` の `SIGNAL_LOST_FOG_ENABLED`（距離の霧・床の近くの霧・流れるもや）。反射を霧なしで見る実験で 0 にしていたが、1 に戻した。
- 霧の調整（12月7日）：F1 の「技術の比較」の一番下の「霧」で、実行中に霧を消したり濃さを変えたりできる（`Renderer::SetFogTuning`、b7 の `DistanceFogScale`・`HeightFogScale`・`MistScale`・`LightShaftScale`。既定は全部1で、撮影と計測は変わらない）。稲光の人影（`lightningFigurePS.hlsl`）は b7 を借りるので `SIGNAL_LOST_NO_FOG_TUNING` で倍率を読まない。Debug・Release 警告0。作者の指示で撮影はしていない（実際の画面で欄が出て霧が消えるかは、作者が見て確かめる）。
- 作者の報告「前よりレイトレがない」（12月7日）：作者が霧の欄で霧を消して見て「霧を消せば十分」とした（霧で映り込みが薄まっていた）。ほかの候補は追っていない。コードを読んで、2段の BVH の古い写しを隠す印（光る色の w）が止まっている物に付かないこと（`writeSlot` で w = 0 にしてから、動いた物の番号だけ 1 にしている）は確かめた。見た目で弱く見える候補は、時間方向に混ぜた床のつや（なめらかになった分、くっきりした映り込みが減る）、レイトレのときだけ弱めた波紋のゆがみ、霧。霧の欄で霧を消して見比べ、まだ弱ければ `--capture` と `--raytracing off` で 01cec3f（2段の BVH の前）と比べる。
- `puddleReflection.hlsli` の IntelliSense のエラー（12月7日に直した）：このファイルだけを開くと「LeakInfo・Light・GetMistEyePosition などが宣言されていません」が約20件出ていた（読み込む側の `wetFloorPS.hlsl` に頼っていたため。ビルドは通っていた）。使う部品を自分で読み込み、床の入力（t0・s0・b10・`FLOOR_FLAG_THRESHOLD`）を `wetFloorInputs.hlsli` へ移し、`common.hlsl` に二重読み込みの防ぎを足した。確かめたこと：この部品だけを読み込む試しのシェーダーが fxc でコンパイルできる、Release・Debug 警告0、60個の .cso のうち59個がバイト単位で同じ、`wetFloorPS.cso` は逆アセンブルで命令が同じ（定数バッファの宣言の順番だけが違う）。見た目が変わらないので撮影はしていない。Visual Studio で開き直して、エラー一覧から消えたかは作者が見て確かめる。
- 全部の部品を単独で開けるようにした（12月7日）：shader の 55個の .hlsli を1つずつ「そのファイルだけを読む試しのシェーダー」で fxc にかけると、19個がエラーだった（読み込む側が先に用意する名前に頼っていた）。それぞれ使う部品を自分で読み込み、読み込む側にしかなかった宣言は順番を変えずに部品へ移した（新しく `samplerState.hlsli`・`litTextureShared.hlsli`・`crtOverlayInputs.hlsli`。`wetFloorInputs.hlsli` に `LIT_PS_IN`・`Hash21`・`ValueNoise` など、`eyeAdaptation.hlsli` に `AutoExposureState`）。`flashlightShadow.hlsli`・`breathingWallDeform.hlsli` に二重読み込みの防ぎを足し、`lightShaftsCS.hlsl` は `SIGNAL_LOST_FIGURE_SHADOW_OWN_INPUTS` で `figureShadow.hlsli` に面を描く側の部品を読ませない。確かめたこと：55個すべてが単独でコンパイルできる、Release・Debug 警告0、60個の .cso のうち57個はバイト単位で同じ、残り3つ（`crtOverlayPS`・`exposurePS`・`lightShaftsCS`）は逆アセンブルの命令が同じ（変更前の .cso にだけ Debug 版のデバッグ情報が付いていた差）。見た目が変わらないので撮影はしていない。注意：Git Bash の sed -i は CRLF を LF に変えてしまう（今回も一度起きて戻した）。シェーダーの書き換えは Edit か、改行を保つ PowerShell で行う。試しのコンパイルは、部品を `#include` して `float4 main() : SV_Target { return 0; }` を足した .hlsl を `fxc -T ps_5_0 -E main -I shader` で。
- 反射に映っていなかった物（12月22日）：`DrainValve`（排水バルブ）と `FuseBox`（配電盤・スイッチ）を BVH に入れた。バルブは西棟の水たまりに映るようになった（`--capture` の前後で確かめた）。BVH の光線が外れたら、小物の箱には当てず天井と床の高さだけで止める（`IntersectRoom` の `includeBoxes`。撮影の72枚ではほぼ変化なし）。残り：配管（`PipeProp`）・吊り電球（`HangingBulb`）・拾う物も BVH に入れるか（配管はモデルを GPU にだけ持っているので、CPU に頂点を残す作りが要る）。バルブを回したときのハンドルの角度は BVH に入れていない。
