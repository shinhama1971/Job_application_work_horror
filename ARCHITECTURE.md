# 設計の概要

「通信途絶」の、クラスの分け方・所有権・1フレームの流れをまとめた資料です。
クラスごとの細かい説明・定数バッファ・経緯は [docs/詳細/ARCHITECTURE_詳細.md](docs/詳細/ARCHITECTURE_詳細.md) にあります。

## 全体の形

```text
Application                      ウィンドウとメッセージループ
  └─ Game                        ゲームループ。各システムを順に呼ぶだけの調整役
      ├─ Scene                   今の画面（1つだけ持つ）
      │   ├─ TitleScene          タイトル（後ろで森を映す）
      │   ├─ IntroScene          導入（受信記録）
      │   ├─ ForestScene         雨の森
      │   ├─ StageScene          1面の進行
      │   ├─ Stage2Scene         2面の進行
      │   └─ ResultScene         結果
      ├─ ObjectManager           Object の所有・検索・遅延の追加と削除
      ├─ GameState / GameSettings / PauseMenu   進行と成績 / 設定と保存 / ポーズの入力
      ├─ Camera、Sound
      └─ 描画の段階               ShadowMap、DDGIVolume、TiledLighting、PostProcess など
```

- `Game` は個別の状態を持たず、`GameState`・`GameSettings`・`ObjectManager` に任せています。
- Scene は「進行の司令塔」で、時間とフェーズだけで決まる演出は小さなクラスに分けています（例：`StagePowerSequence` 電力の復旧、`Stage1CorridorFlood` 押し寄せる濁流、`SurveillancePatrol` 監視カメラ）。
- 置き場所はコードに書かず、配置ファイル（`assets/layout/*.txt`）から読みます。Unity で作った配置エディターで動かすと、Debug 版のゲームはその場で読み直します。

## 所有権

| 物 | 持ち方 |
|---|---|
| `Game`、今の `Scene`、描画の段階 | `std::unique_ptr`（1つだけが持つ） |
| Object の実体 | `ObjectManager` が `std::vector<std::unique_ptr<Object>>` で持つ。検索で返すポインタは持たない |
| DirectX のリソース、XAudio2 | `Microsoft::WRL::ComPtr` |
| 同じモデルの頂点・テクスチャ | `ModelCache` だけ `std::shared_ptr` で共有（終了時に D3D デバイスより先に解放） |

- 手で `delete` はしません。
- Object の追加と削除は、一覧をたどり終わった後にまとめて行い、たどっている途中で一覧が壊れないようにしています。

## 1フレームの流れ

```text
Game::Update
  Scene::Update → ObjectManager::UpdateAll → 削除の予約を反映 → Scene の切り替え → 追加の予約を反映

Game::Draw
  1. 点光源を集めて GPU へ送る
  2. 影（懐中電灯の影、揺れる電球と稲光の全方向の影）
  3. 深度プリパス → SSAO と接触影 → DDGI（間接光）→ タイルごとの光源の一覧（Compute Shader）
  4. 本描画（壁・床・水面・人影。水面と鏡はシェーダーの中でレイ反射）
  5. 画面効果（ブルーム → 自動露出 → 恐怖の画面効果 → ACES のトーンマッピング）
  6. HUD → デバッグ画面（Debug 版だけ）
```

上限は約60fps です。光源や Object は CPU で視錐台の外を省いてから描きます。

## CPU と GPU の分け方

| GPU（並列の計算） | CPU（分岐が多い・結果をすぐ使う） |
|---|---|
| 画素ごとの光、DDGI、SSAO、タイルの光源の一覧、自動露出、波のシミュレーション、草の揺れ | ゲームの進行、当たり判定、視錐台カリング、音の遮りの判定、壁の文字を読めたかの判定 |

当たり判定のように、結果をゲームの進行に使う処理は、GPU からの読み戻しを待たないよう CPU に置いています。

## 決めごと

- `dynamic_cast` は `ObjectManager::CastObject<T>` の中だけで使います（ほかの基底クラスも継承している型の変換に必要なため）。
- 関数が長くなったら（目安100行）、同じクラスの小さな関数に分けます。元の関数には「何をどの順にするか」だけを残します。
- ファイルは役割ごとに分けます（目安700行）。例：1面は `StageSceneEvents.cpp`（進行）・`StageSceneLoop.cpp`（ループ廊下）・`StageSceneScares.cpp`（驚かせる演出）。
- 行数だけを理由にクラスを増やしません（依存が減らない分割はしない）。
- C++ と HLSL で共有する定数バッファは、大きさとメンバーの位置を `static_assert` で確かめています。
- Release・Debug とも、警告レベル /W4 で警告0を保っています。
