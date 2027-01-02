# StarRelayRaw — ToyLib でゲームループを組む

**このサンプルの到達点**　[配置表](GameApp.cpp)に星を1個追加し、[Round](Round.h) のクリア条件と一致させます。必要な素材はこの作品の [Assets](Assets) にあります。

Toby が星を集めて師匠に届けるゲームです。ToyLib の描画・入力・音声を使い、星の回収や勝敗を判定する順序を C++ で組み立てます。

## ビルドと起動

[環境構築](../../doc/setup/README.md)の後、[ランチャー](../../doc/setup/launcher.md)で `StarRelayRaw` を選びます。macOS・Linux はリポジトリ直下から次を実行します。

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp --game StarRelayRaw
```

Windows は `tools\Scripts\build-windows.cmd` でビルドし、`.\build\ninja\Debug\GameApp.exe --game StarRelayRaw` で起動します。

## 遊び方

矢印キーまたは左スティックで移動し、星を 8 個集めると中央に師匠が登場します。制限時間の 25 秒以内に近づいて 決定（既定は Z）で星を渡します。
移動か磁石の使用で計測を開始します。トゲに触れると残り時間が 3 秒減ります。

| 操作 | キーボードの初期設定 | パッド |
|---|---|---|
| 移動 | 矢印 | 左スティック |
| 磁石と無敵（1.5 秒、再使用まで 5 秒） | V | North（上） |
| ジャンプ・受け渡し | Z | Confirm |
| ポーズ・再開 | Enter | Start |
| メニューの選択 | ↑・↓、W・S、I・K | 左右スティックまたは十字キーの上下 |
| 決定 | Z | Confirm |
| ポーズをキャンセルして再開 | X、Esc | Cancel |

ポーズ中は「再開」「やり直す」から選びます。クリア・時間切れの画面では「再挑戦」を決定します。

## 最初に変更するところ

[GameApp.cpp](GameApp.cpp) の `locations` の先頭を `Vector2(-13, 7)` から `Vector2(0, 7)` に変え、再ビルドします。星が中央寄りに移り、表示が **0 / 8** のままなら成功です。

次に `locations` の末尾へ `Vector2(-12, -5)` を追加し、[Round.h](Round.h) の `StarCount` を 9 にして再ビルドします。`Reset` の `static_assert` はこの2か所の個数を照合します。**8 / 9** では師匠が現れず、最後の星で現れれば成功です。実習後は座標と個数を元に戻してからテストします。

## コードを読む順番

1. `InitGame` → `Reset` で、地形を作り、配置表に沿って星を並べる処理を探します。
2. `UpdateGame` → `UpdateRound` → `UpdateStars` で、時間切れ、トゲ、星の順に判定する理由を考えます。
3. `SpawnMaster` で師匠が登場した後、`ProcessInput` の `CanDeliver()` で 決定ボタンがジャンプから配達に変わる条件を確認します。

## 仕組みを詳しく見る

- [GameApp.cpp](GameApp.cpp) で地形、カメラ、キャラクター、星、トゲ、画面に重ねる表示（HUD）を組み立てます。移動は DirMoveComponent、ジャンプと接地は GravityComponent と足元の ColliderComponent を使います。
- 足音はプレイヤーの SoundComponent で管理し、接地して水平移動している間だけループ再生します。停止・ジャンプ・ポーズ・結果表示で止めます。ポーズと結果表示には ChoiceListActor と UIStack を使います。
- [Round.h](Round.h) で制限時間、ペナルティ、無敵時間、受け渡し条件を管理します。
- モデル、音声、フォント、地形はすべて [作品内の Assets](Assets) から読み込みます。主人公の glTF は同じフォルダの BIN と PNG も使います。F10 編集・配置チェックは対象外。

## 動作確認

共通ランチャーには ToyKit が含まれます。単独テストの StarRelayRawSmoke は ToyLib だけにリンクし、作品内の素材で動作します。起動後に足音の再生・停止、ジャンプ、着地、ポーズ、再挑戦を検証し、約 1.5 秒描画して終了します。リポジトリのルートから以下を実行します。

```sh
cmake --build build/ninja-debug --target GameTests StarRelayRawSmoke
ctest --test-dir build/ninja-debug -R StarRelayRawTests --output-on-failure
(cd build/ninja-debug && ./tests/StarRelayRawSmoke GL)
```
