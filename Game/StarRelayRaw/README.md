# Star Relay (ToyLib)

[Star Relay](../StarRelay/README.md) と比較するための固定ステージ版。ビルド先で
`./GameApp --game StarRelayRaw` を実行する。元版は `./GameApp --game StarRelay`。

矢印キーまたは左スティックで移動し、星を 8 個集めると中央に師匠が登場する。制限時間の 25 秒以内に近づいて A ボタンで星を渡す。
移動か磁石の使用で計測開始。トゲに触れると残り時間が 3 秒減る。

| 操作 | キーボードの初期設定 | パッド |
|---|---|---|
| 移動 | 矢印 | 左スティック・十字キー |
| 磁石と無敵（1.5 秒、再使用まで 5 秒） | V | Y |
| ジャンプ・受け渡し | Z | A |
| ポーズ・再開 | Enter | Start |
| メニューの選択 | ↑・↓ または W・S | 十字キー上下 |
| 決定 | Z | A |
| ポーズをキャンセルして再開 | X | B |

ポーズ中は「再開」「やり直す」から選ぶ。クリア・時間切れの画面では「再挑戦」を決定する。

## 比較する箇所

- [GameApp.cpp](GameApp.cpp) で地形、カメラ、キャラクター、星、トゲ、HUD を直接構築する。移動は DirMoveComponent、ジャンプと接地は GravityComponent と足元の ColliderComponent を使う。
- 足音はプレイヤーの SoundComponent で管理し、両版とも接地して水平移動している間だけループ再生する。停止・ジャンプ・ポーズ・結果表示で止める。ポーズと結果表示には ChoiceListActor と UIStack を使う。
- [Round.h](Round.h) で制限時間、ペナルティ、無敵時間、受け渡し条件を管理する。
- モデル、音声、フォント、地形はすべて [作品内の Assets](Assets) から読み込む。主人公の glTF は同じフォルダの BIN と PNG も使う。F10 編集・配置チェックは対象外。

## 動作確認

共通ランチャーには ToyKit が含まれる。StarRelayRawSmoke は ToyLib だけにリンクし、ToyKit の素材も使わない。起動後に足音の再生・停止、ジャンプ、着地、ポーズ、再挑戦を検証し、約 1.5 秒描画して終了する。リポジトリのルートから以下を実行する。

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target GameApp GameTests StarRelayRawSmoke
ctest --test-dir build -R StarRelayRawTests --output-on-failure
(cd build && ./tests/StarRelayRawSmoke)
```
