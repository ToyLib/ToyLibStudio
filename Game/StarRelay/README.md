# StarRelay — ToyKit の C++ API でゲームを定義する

**このサンプルの到達点**　[MakeRunLayout](Scenes/RunScene.cpp) に星を1個追加し、配置数がフェーズの切り替え条件に反映されることを確かめます。シーン、行動、HUD はすべてこの作品の C++ で定義します。

ToyKit の C++ API で、Toby が星を集めて師匠に届けるゲームを作ります。モデルと音声は ToyKit の標準素材を使います。

## コードを読む順番

- [GameApp.cpp](GameApp.cpp) でキャラクターの行動と、ゲームの舞台になる Run シーンを登録します。
- [RunScene.cpp](Scenes/RunScene.cpp) でキャラクター、配置、環境、画面の表示枠（HUD）、ゲームの進行段階（フェーズ）を定義します。主人公の名札は `MakeToby` の `toby.name` で指定します。
- [Delivery.cpp](Scenes/Delivery.cpp) で入力、師匠の出迎え、巡回の動きを定義します。
- [RelayScene.h](Scenes/RelayScene.h) は星の回収、勝敗判定、HUD の更新を担当します。

## ビルドと起動

[環境構築](../../doc/setup/README.md)の後、[ランチャー](../../doc/setup/launcher.md)で `StarRelay` を選びます。macOS・Linux はリポジトリ直下から次を実行します。

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp --game StarRelay
```

Windows は `tools\Scripts\build-windows.cmd` でビルドし、`.\build\ninja\Debug\GameApp.exe --game StarRelay` で起動します。

矢印キーか左スティックで移動し、V（North）で磁石、決定（既定は Z / East）でジャンプします。移動か磁石で計測開始。トゲに触れると残り時間が3秒減ります。25秒以内に星を8個集め、中央の師匠の近くで 決定（既定は Z / East）を押すとクリアです。

## 最初に変更するところ

以下のコマンドは macOS・Linux 向けです。Windows では [再ビルド手順](../../doc/setup/launcher.md) を参照してください。

1. [RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunLayout` で `star("Star01", -13, 7)` の X を 0 に変更します。通常のビルドなら `cmake --build --preset debug-run`、単独ビルドなら `cmake --build build/relay-clean --target PrepareRun` を実行します。星が中央寄りに移り、表示が **0 / 8** のままなら成功です。
2. [Delivery.cpp](Scenes/Delivery.cpp) の `WelcomeBehavior` で注視時間の係数を `1.5f` から `3.f` に変えて再ビルドします。星をすべて集めて師匠に近づき、左右に移動して反応を確認します。

9個目を追加するには、配置表の Star08 に続けて `star("Star09", -12, -5)` を加えます。`DefineWorld` が Stars を数え、`MakeRunPhases` がその個数を師匠の登場条件に使います。再ビルド後に **8 / 9** では師匠が現れず、**9 / 9** で現れることを確かめます。テスト前に配置を元に戻してください。

## キャラクターと行動定義

`CharacterDesc` はキャラクターの名前、モデル、動きなどをまとめた設定です。行動を読むときは、いつ何をするか決める **Behavior** と、移動やジャンプを実行する **Action** を順に追います。

- Toby の身体・モーション・入力設定は [RunScene.cpp](Scenes/RunScene.cpp) の `MakeToby` で作り、`DefineWorld()` で `RegisterPlayer` に渡します。状態は [Delivery.cpp](Scenes/Delivery.cpp) の `CourierStateMachine` で定義し、`AssignTo("Toby")` で割り当てます。Field の入力から移動、ジャンプ、磁石を要求します。
- Master は `MakeMaster` で定義し、解決済みのテンプレートから `MakeNPCFactory` で作った生成関数を `RegisterNPC` に渡します。状態には [Delivery.cpp](Scenes/Delivery.cpp) の `Receptionist` を割り当てます。Waiting と Greeting の遷移は `ReceptionistStateMachine` で定義します。
- 各状態の Behavior が必要な Action を宣言します。標準 Action はロールに応じて登録され、固有の技はキャラクターの定義から登録されます。未登録の Action は生成時にエラーになります。配置の `type` と `AssignTo` には同じキャラクター ID を使います。

## 巡回の制作例

[Delivery.cpp](Scenes/Delivery.cpp) の `Delivery::RegisterStates()` で `.AssignTo("Master")` を `Receptionist` から `ReceptionistPatrol` に移して再ビルドします。`PatrolBehavior` が配置地点から X 方向へ 2 進み、元の位置に戻ります。待機中も巡回中もプレイヤーが近づくと出迎えます。

## C++ で配置を変える

[RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunLayout` で初期配置を作り、`DefineWorld()` から `SetLayout()` に渡します。変更後は再ビルドします。

- `star(id, x, z)` を追加すると必要な回収数が増えます。高さは地形に合わせます。
- `spike(id, start, end, period, phase)` で往復経路を作ります。1 往復の時間は秒、開始角度は度で指定します。ID は重複させません。
- `layout.playArea` は X ±16、Z ±9。固定カメラを変えるには `layout.markers` に異なる座標の `CameraEye` と `CameraTarget` を追加します。

## 環境と音声

[RunScene::DefineEnvironment()](Scenes/RunScene.cpp) で晴天の 14 時 43 分に時刻を固定します。照明と霧は `EnvironmentDesc` で調整します。`SetAudio({.mode = BGMMode::Stop})` は前のシーンの BGM を停止します。効果音はゲーム中の操作に応じて再生します。

## HUD

[MakeRunHud](Scenes/RunScene.cpp) で 7 個の枠を作り、`DefineUI()` から `SetHudLayout()` に渡します。Header と Footer の子要素は親の左上からの相対位置で指定します。色とサイズは各枠の `widget`、Controls の操作説明や Score・Goal・Pulse の更新は [RelayScene::DefineUI()](Scenes/RelayScene.h)、標準 HUD の InteractionHint の表示条件は `CanDeliver()` で調整します。変更後は再ビルドします。

## C++ でフェーズを切り替える

[RunScene.cpp](Scenes/RunScene.cpp) の `MakeRunPhases(starCount)` で星集め（Collect）と配達（Deliver）を定義し、`SetPhases()` で登録します。星を拾うたびに `Item.Collected` を発行し、星の個数に達すると中央に師匠が登場します。制限時間内に師匠に近づき、決定ボタンで星を渡します。

## 師匠の出迎えを試す

Run で星をすべて集めてから Toby を師匠に近づけ、向きと距離を変えて確認します。

1. 水平距離が 3.5 以内になると、条件 `StarRelay.InDeliveryRange` が成立して Waiting から Greeting に切り替わります。
2. `WelcomeBehavior::Lifecycle` が Greeting に切り替わったときに停止を要求し、注視時間を決めます。`Tick` はその間だけ `ToyKit.FaceTarget` を要求します。既定は 1.5 秒。
3. 距離が 4 を超えるか、対象が消えると Waiting に戻ります。もう一度近づくと出迎えが始まります。

星の所持数と受け渡し成立は [RelayScene.h](Scenes/RelayScene.h) で判定します。

## 時間の調整

`CourierBehavior::Input` が Y で `StarRelay.Magnet` を要求します。`MakeToby` の `ApplyEffect` が要求を `StarRelay.Pulse` に結び付け、`RelayScene::ConfigureRuntime` に登録した処理が残り時間を確認します。

[RelayScene.h](Scenes/RelayScene.h) の `PulseCooldownSec` は発動から再使用までの秒数（5 秒）、`PulseDurationSec` は磁石と無敵の持続時間（1.5 秒）、`HitProtectionSec` は被弾後の無敵時間（1.3 秒）。磁石はゲージが 100% になると再使用できます。ポーズ中は制限時間と各タイマーが止まります。

制限時間と固定カメラの既定位置は [RelayScene.h](Scenes/RelayScene.h) で設定します。
モデル・地形・効果音・フォントは [ToyKit 標準アセット](../../doc/toykit/standard-assets.md) を参照します。キャラクター設定とシーンは Star Relay 専用。

## 単独ビルドとテスト

C++ の定義だけで遊べることを、専用のビルド先で確認できます。

### ToyKit 版だけをビルドする場合

リポジトリ直下から単一構成の CMake で実行します。次の構成は通常のゲーム選択を変更せず、StarRelay だけをランチャーに登録します。

```sh
cmake -S . -B build/relay-clean -DTOY_KIT_GAME=StarRelay -DBUILD_TESTING=ON
cmake --build build/relay-clean --target PrepareRun -j 8
./build/relay-clean/GameApp --game StarRelay
```

引数なしの `./build/relay-clean/GameApp` でも一覧から選べます。StarRelay 本体は Kit 単体で動作します。Studio が GearDebug を登録するため、開発者モードでは F3・F4 を使えます。シーン編集は無効。ランチャーは Studio が提供し、ゲーム側の登録コードはどちらの起動方法でも共通。

### 独立性の確認

次のコマンドはリポジトリ直下から実行します。描画テストはウィンドウを開ける環境で実行します。

```sh
cmake --build build/relay-clean -j 8
ctest --test-dir build/relay-clean --output-on-failure
```

| テスト | 確認する内容 |
|---|---|
| StarRelayAppSmoke | 本編の Application を Kit 単体で起動し、Run の生成・診断・再開・終了を確認 |
| StarRelaySmoke | 仮想ゲームパッドで移動・配達・時間切れ・再開を確認 |

Kit 単体だけを確認する場合は `--target StarRelayAppSmoke` でビルドし、ビルド先から `./StarRelayAppSmoke GL` または `./StarRelayAppSmoke VK` を実行します。これは動作確認後に自動終了するテスト。

### シーンの検査

`StarRelayAppSmoke` は初回と再開後に `CheckScene()` で配置と HUD を検査します。師匠がいない、星がゼロ、プレイヤー・師匠・星・トゲの巡回端点が範囲外、トゲに終点がない、カメラの指定が不完全、といった場合は定義元と対象 ID を表示します。HUD は 7 枠の ID・型と widget 設定を確認します。ゲーム固有の条件は [SceneChecks.h](Scenes/SceneChecks.h) にまとめています。

### 登録情報の確認

`Delivery::RegisterBehaviors()` で C++ の Behavior を登録し、各状態で `.Behavior<WelcomeBehavior>()` のように型を指定します。[API 一覧](Generated/CharacterAPI.json) と LuaLS 用の型定義は共通ビルドが出力する開発用資料。ゲームはこれらを読み込みません。登録を変更したら `PrepareRun` で再生成し、`ctest --test-dir build/relay-clean -R StarRelayAPIIndex` で確認します。
