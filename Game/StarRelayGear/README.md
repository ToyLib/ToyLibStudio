# Star Relay Gear

[3版を比べる実習](../../doc/examples/star-relay.md) · [Raw 版](../StarRelayRaw/README.md) · [ToyKit 版](../StarRelay/README.md)

Toby を操作し、25 秒以内に星をすべて集めて師匠に渡します。星の場所は Gear の画面で、ボタンを押したときの動作は Lua で変更できます。

## 起動する

[ランチャーの作品選択](../../doc/setup/launcher.md) で `StarRelayGear` を選びます。比較するときは `StarRelay` と `StarRelayRaw` も選びます。macOS・Linux ではリポジトリ直下で次を実行します。Windows は [起動手順](../../doc/examples/star-relay.md#まず3版を起動する) を参照してください。

```sh
cmake -S . -B build
cmake --build build --target PrepareRun -j 8
./build/GameApp --game StarRelayGear
```

矢印キーか左スティックで移動し、Z（パッドの A）でジャンプ、V（パッドの Y）で磁石と無敵を発動します。トゲに触れると残り時間が 3 秒減ります。最後の星を拾ったら中央の師匠に近づき、Z（パッドの A）で渡します。

## 最初に変更するところ

1. 開発者モードで **F10 → Layout** を開き、Run の `Star01` の X を −13 から 0 に変更します。**Save and restart** で星が中央寄りに移り、表示が **0 / 8** のままなら成功です。[9個目を追加する実習](../../doc/examples/star-relay.md#9個目の星を追加する) では `Stars` グループと師匠の登場条件の関係を確認できます。
2. ランチャーに戻り、**ToyKit Gear → Asset Designer → キャラクター** で StarRelayGear の Master を開きます。Behavior Designer の Greeting で注視時間 `duration` を 1.5 秒から 3 秒に変更します。Play で標的を 3.5 以内に置き、左右に動かして確認します。4 より遠くへ離れてから近づくと再び出迎えます。

リポジトリ直下で起動するとソース側の作品データを編集します。`build` 内で起動するとコピー側が対象になります。コピー側だけに保存した変更は再ビルド時に上書きされることがあります。

## コードを読む順番

磁石のボタンを押したときの処理をたどります。`KitGear` 内の JSON は設定を記録するファイル、Lua はキャラクターの動きを書くスクリプトです。

1. [Toby.json](KitGear/Characters/Toby.json) の `stateGraph` は `Courier` です。これは Toby の状態と行動の組み合わせに付けた名前です。
2. [StateGraphs/Courier.json](KitGear/StateGraphs/Courier.json) の `Field` は、Lua の `StarRelayGear.Courier` を使います。
3. [Courier.lua](KitGear/Scripts/Behaviors/Courier.lua) の `input:pressed("Y")` から `StarRelayGear.Magnet` を要求します。キーボードでは V がこの入力に対応します。
4. [Toby.json](KitGear/Characters/Toby.json) の `ApplyEffect` が [RelayScene.h](../StarRelay/Scenes/RelayScene.h) の `StarRelay.Pulse` を呼びます。ゲージが満タンなら磁石が発動します。

## C++ 版と見比べる

| 変更する内容 | Gear 版の編集先 | C++ 版の定義 |
|---|---|---|
| Toby のネームボードと師匠の外見 | [Toby](KitGear/Characters/Toby.json) の `name`、[Master](KitGear/Characters/Master.json) | [MakeToby / MakeMaster](../StarRelay/Scenes/RunScene.cpp) |
| 星、トゲの経路、師匠の位置 | [Layout](KitGear/Scenes/Run/Layout.json) | MakeRunLayout |
| 時刻、霧、BGM | [Environment](KitGear/Scenes/Run/Environment.json)、[Audio](KitGear/Scenes/Run/Audio.json) | DefineEnvironment |
| スコアと磁石ゲージの位置・色 | [HUD](KitGear/HUDs/Run.json) | MakeRunHud |
| 移動、ジャンプ、磁石の入力 | [Courier](KitGear/StateGraphs/Courier.json) → [Courier.lua](KitGear/Scripts/Behaviors/Courier.lua) | [CourierBehavior](../StarRelay/Scenes/Delivery.cpp) |
| 師匠の待機と出迎え | [Receptionist](KitGear/StateGraphs/Receptionist.json) → [Welcome.lua](KitGear/Scripts/Behaviors/Welcome.lua) | ReceptionistStateMachine / WelcomeBehavior |
| 星集めから配達への切り替え | [Events](KitGear/Events.json)、[Phases](KitGear/Scenes/Run/Phases.json) | MakeRunPhases |

## 師匠を巡回させる

巡回を試すには Master の State Machine を [ReceptionistPatrol](KitGear/StateGraphs/ReceptionistPatrol.json) に変更します。[Patrol.lua](KitGear/Scripts/Behaviors/Patrol.lua) が配置地点からの往復を担当します。待機中も巡回中も出迎えが優先されます。試した後は `Receptionist` に戻してください。

## C++ が担当する部分

[GameApp.cpp](GameApp.cpp) は Gear のデータをマウントし、[GameFlow](KitGear/GameFlow.json) の Run、磁石の Action、距離の判定条件を登録します。全回収時に `StarRelayGear.AllStarsCollected` を発行し、Phases の Deliver で `targetId` が Master の NPC を出現させます。

星の回収、トゲの判定、制限時間、磁石の効果、受け渡し、画面に表示する数値の更新は ToyKit 版と Gear 版で共通の [RelayScene.h](../StarRelay/Scenes/RelayScene.h) にあります。磁石の効果は本編で確認します。

## 検証する

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target StarRelayGearSmoke LuaActionScan CharacterAPI -j 8
ctest --test-dir build -R StarRelayGearAPIIndex --output-on-failure
python3 tools/Scripts/behavior_inventory.py --game StarRelayGear --scanner build/LuaActionScan --output build/relay-gear-audit.json
(cd build && ./StarRelayGearSmoke GL)
```

描画テストは仮想ゲームパッドで移動、ジャンプ、磁石、被弾、配達、再開、時間切れを確認します。Vulkan 環境では GL を VK に変更します。
