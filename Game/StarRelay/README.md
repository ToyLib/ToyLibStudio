# Star Relay

ToyKit の C++ API だけで星集めと配達を作るサンプル。主人公 Toby を動かし、星をすべて集めて中央の師匠に渡す。モデル・音声は ToyKit 標準素材を使う。

- [GameApp.cpp](GameApp.cpp) でキャラクターの行動と Run シーンを登録する。
- [RunScene.cpp](Scenes/RunScene.cpp) でキャラクター、配置、環境、HUD、フェーズを定義する。主人公のネームボードは `MakeToby()` の `toby.name` で指定する。
- [Delivery.cpp](Scenes/Delivery.cpp) で入力、師匠の出迎え、巡回の動きを定義する。
- [RelayScene.h](Scenes/RelayScene.h) は [Gear 版](../StarRelayGear/README.md) と共通で、星の回収、勝敗判定、HUD の更新を担当する。

## ビルドと起動

リポジトリ直下から単一構成の CMake で実行する。次の構成は通常のゲーム選択を変更せず、StarRelay だけをランチャーに登録する。

```sh
cmake -S . -B build/relay-clean -DTOY_KIT_GAME=StarRelay -DBUILD_TESTING=ON
cmake --build build/relay-clean --target PrepareRun -j 8
cd build/relay-clean
./GameApp --game StarRelay
```

引数なしの `./GameApp` でも一覧から選べる。StarRelay 本体は Kit 単体で動作する。Studio が GearDebug を登録するため、開発者モードでは F3・F4 を使える。シーン編集は無効。ランチャーは Studio が提供し、ゲーム側の登録コードはどちらの起動方法でも共通。

## 最初に変更するところ

1. [RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunLayout()` で `Star01` の座標を変更する。リポジトリ直下から `cmake --build build/relay-clean --target PrepareRun` を実行し、星の位置を確認する。
2. [Delivery.cpp](Scenes/Delivery.cpp) の `WelcomeBehavior` で注視時間の係数を `1.5f` から `3.f` に変えて再ビルドする。星をすべて集めて師匠に近づき、左右に移動して反応を確認する。

## 独立性の確認

次のコマンドはリポジトリ直下から実行する。描画テストはウィンドウを開ける環境で実行する。

```sh
cmake --build build/relay-clean -j 8
ctest --test-dir build/relay-clean --output-on-failure
```

| テスト | 確認する内容 |
|---|---|
| StarRelayAppSmoke | 本編の Application を Kit 単体で起動し、Run の生成・診断・再開・終了を確認 |
| StarRelaySmoke | 仮想ゲームパッドで移動・配達・時間切れ・再開を確認 |

Kit 単体だけを確認する場合は `--target StarRelayAppSmoke` でビルドし、ビルド先から `./StarRelayAppSmoke GL` または `./StarRelayAppSmoke VK` を実行する。これは動作確認後に自動終了するテスト。

## キャラクターと行動定義

各シーンの生成時に Kit 標準の Desc を作り、作品固有の項目を C++ で設定する。

- Toby の身体・モーション・入力設定は [RunScene.cpp](Scenes/RunScene.cpp) の `MakeToby()` で作り、`DefineWorld()` で `RegisterPlayer` に渡す。状態は [Delivery.cpp](Scenes/Delivery.cpp) の `CourierStateMachine` で定義し、`AssignTo("Toby")` で割り当てる。Field の入力から移動、ジャンプ、磁石を要求する。
- Master は `MakeMaster()` で定義し、`RegisterNPC` に登録した生成関数から `CreateNPC` に渡す。状態には [Delivery.cpp](Scenes/Delivery.cpp) の `Receptionist` を割り当てる。Waiting と Greeting の遷移は `ReceptionistStateMachine` で定義する。
- 各状態の Behavior が必要な Action を宣言し、キャラクター生成時に自動装備する。未登録の Action は生成時にエラーになる。配置には従来と同じキャラクター ID を使う。

## 巡回の制作例

[Delivery.cpp](Scenes/Delivery.cpp) の `Delivery::RegisterStates()` で `.AssignTo("Master")` を `Receptionist` から `ReceptionistPatrol` に移して再ビルドする。`PatrolBehavior` が配置地点から X 方向へ 2 進み、元の位置に戻る。待機中も巡回中もプレイヤーが近づくと出迎える。

## 登録情報の確認

`Delivery::RegisterBehaviors()` で C++ の Behavior を登録し、各状態で `.Behavior<WelcomeBehavior>()` のように型を指定する。[API 一覧](Generated/CharacterAPI.json) と LuaLS 用の型定義は共通ビルドが出力する開発用資料。ゲームはこれらを読み込まない。登録を変更したら `PrepareRun` で再生成し、`ctest --test-dir build/relay-clean -R StarRelayAPIIndex` で確認する。

## C++ で配置を変える

[RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunLayout()` で初期配置を作り、`DefineWorld()` から `SetLayout()` に渡す。変更後は再ビルドする。

- `star(id, x, z)` を追加すると必要な回収数が増える。高さは地形に合わせる。
- `spike(id, start, end, period, phase)` で往復経路を作る。周期は秒、開始位相は度。ID は重複させない。
- `layout.playArea` は X ±16、Z ±9。固定カメラを変えるには `layout.markers` に異なる座標の `CameraEye` と `CameraTarget` を追加する。

## 環境と音声

[RunScene::DefineEnvironment()](Scenes/RunScene.cpp) で晴天の 14 時 43 分に時刻を固定する。照明と霧は `EnvironmentDesc` で調整する。`SetAudio({.mode = BGMMode::Stop})` は前のシーンの BGM を停止する。効果音はゲーム中の操作に応じて再生する。

## HUD

[MakeRunHud()](Scenes/RunScene.cpp) で 7 個の枠を作り、`DefineUI()` から `SetHudLayout()` に渡す。Header と Footer の子要素は親の左上からの相対位置で指定する。色とサイズは各枠の `widget`、Controls の操作説明や Score・Goal・Pulse の更新は `DefineUI()`、Deliver の表示条件は `CanDeliver()` で調整する。変更後は再ビルドする。

## C++ でフェーズを切り替える

[RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunPhases(starCount)` で星集め（Collect）と配達（Deliver）を定義し、`SetPhases()` で登録する。星を拾うたびに `Item.Collected` を発行し、星の個数に達すると中央に師匠が登場する。制限時間内に師匠に近づき、A ボタンで星を渡す。

## 師匠の出迎えを試す

Run で星をすべて集めてから Toby を師匠に近づけ、向きと距離を変えて確認する。

1. 水平距離が 3.5 以内になると、条件 `StarRelay.InDeliveryRange` が成立して Waiting から Greeting に切り替わる。星を持っていなくても出迎える。
2. `WelcomeBehavior::Lifecycle` が入場時に停止を要求し、注視時間を決める。`Tick` はその間だけ `ToyKit.FaceTarget` を要求する。既定は 1.5 秒。
3. 距離が 4 を超えるか、対象が消えると Waiting に戻る。もう一度近づくと出迎えが始まる。

星の所持数と受け渡し成立は RunScene が判定する。磁石の効果も RunScene が `StarRelay.Pulse` サービスとして提供する。

## シーンの検査

`StarRelayAppSmoke` は初回と再開後に `CheckScene()` で配置と HUD を検査する。師匠がいない、星がゼロ、プレイヤー・師匠・星・トゲの巡回端点が範囲外、トゲに終点がない、カメラの指定が不完全、といった場合は定義元と対象 ID を表示する。HUD は 7 枠の ID・型と widget 設定を確認する。ゲーム固有の条件は [SceneChecks.h](Scenes/SceneChecks.h) にまとめている。

## 時間の調整

[RelayScene.h](Scenes/RelayScene.h) の `PulseCooldownSec` は発動から再使用までの秒数（5 秒）、`PulseDurationSec` は磁石と無敵の持続時間（1.5 秒）、`HitProtectionSec` は被弾後の無敵時間（1.3 秒）。磁石はゲージが 100% になると再使用できる。ポーズ中は制限時間と各タイマーが止まる。

制限時間と固定カメラの既定位置は [RelayScene.h](Scenes/RelayScene.h) で設定する。
モデル・地形・効果音・フォントは [ToyKit 標準アセット](../../doc/toykit/standard-assets.md) を参照する。キャラクター設定とシーンは Star Relay 専用。
