# 設計の概要

クラスの分け方・所有権・1フレームの流れをまとめています。
クラスごとの細かい説明は [docs/詳細/ARCHITECTURE_詳細.md](docs/詳細/ARCHITECTURE_詳細.md) にあります。

## 全体の形

```text
Application                      ウィンドウとメッセージループ
  └─ Game                        ゲームループ。各システムを順に呼ぶだけ
      ├─ Scene                   今の画面（1つだけ持つ）
      │   ├─ TitleScene / IntroScene / ForestScene
      │   ├─ StageScene          1面
      │   ├─ Stage2Scene         2面
      │   └─ ResultScene
      ├─ ObjectManager           Object の所有・検索・遅れての追加と削除
      ├─ GameState / GameSettings / PauseMenu
      ├─ Camera、Sound
      └─ 描画の段階               ShadowMap、DDGIVolume、TiledLighting、RayTracingScene、PostProcess など
```

- `Game` は状態を持たず、`GameState`・`GameSettings`・`ObjectManager` に任せます。
- Scene は進行をまとめる役です。時間で進む演出は小さなクラスに分けます（例：`StagePowerSequence` 電気の復旧、`Stage1CorridorFlood` 濁流）。
- 置き場所はコードに書かず、配置ファイル（`assets/layout/*.txt`）から読みます。Unity のマップエディターで書き出すと、Debug 版はその場で読み直します。

## 所有権

| 物 | 持ち方 |
|---|---|
| `Game`、今の `Scene`、描画の段階 | `std::unique_ptr` |
| Object | `ObjectManager` が `std::vector<std::unique_ptr<Object>>` で持つ。検索で返すポインタは持ち主にならない |
| DirectX のリソース、XAudio2 | `Microsoft::WRL::ComPtr` |
| 同じモデルの頂点・テクスチャ | `ModelCache` だけ `std::shared_ptr` で共有 |

手で `delete` はしません。Object の追加と削除は、一覧をたどり終わった後にまとめて行います。

## 1フレームの流れ

```text
Game::Update
  Scene::Update → ObjectManager::UpdateAll → 削除 → Scene の切り替え → 追加

Game::Draw
  1. 点光源を集めて GPU へ送る。BVH は形が変わったときだけ別スレッドで作り直す
  2. 影（懐中電灯、揺れる電球と稲光の全方向の影）
  3. 深度プリパス → SSAO → DDGI → タイルごとの光源の一覧
  4. 本描画（床・水たまり・鏡は、シェーダーの中で BVH をたどって反射を求める）
  5. 画面効果（ブルーム → 自動露出 → 恐怖の効果 → ACES）
  6. HUD → デバッグ画面
```

## CPU と GPU の分け方

| GPU | CPU |
|---|---|
| 画素ごとの光、レイの反射、DDGI、SSAO、タイルの光源、自動露出、波、草 | ゲームの進行、当たり判定、視錐台カリング、BVH を作る、音の遮り |

当たり判定のように結果をすぐ使う処理は、GPU からの読み戻しを待たないよう CPU に置いています。

## 決めごと

- `dynamic_cast` は `ObjectManager::CastObject<T>` の中だけで使う。
- 関数は目安100行、ファイルは目安700行で、役割ごとに分ける。行数だけを理由にクラスは増やさない。
- C++ と HLSL で共有する定数バッファは、大きさと位置を `static_assert` で確かめる。
- Release・Debug とも、警告レベル /W4 で警告0。
