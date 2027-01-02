# StarRelayGear — Gear と Lua でゲームを編集する

**このサンプルの到達点**　Layout で星を1個追加し、保存した配置を [RunScene](Scenes/RunScene.h) が読み取って配達へ進むまでを確認します。ゲーム固有の処理はこの作品の C++ に、編集データは [KitGear](KitGear) にあります。

Toby を操作し、25 秒以内に星をすべて集めて師匠に渡します。星の場所は Gear の画面で、ボタンを押したときの動作は Lua で変更できます。

## 起動する

[環境構築](../../doc/setup/README.md)の後、[ランチャー](../../doc/setup/launcher.md)で `StarRelayGear` を選びます。macOS・Linux はリポジトリ直下から次を実行します。

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp --game StarRelayGear
```

Windows は `tools\Scripts\build-windows.cmd` でビルドし、`.\build\ninja\Debug\GameApp.exe --game StarRelayGear` で起動します。

矢印キーか左スティックで移動し、決定（既定は Z / East）でジャンプ、V（North）で磁石と無敵を発動します。移動か磁石で計測が始まります。トゲに触れると残り時間が 3 秒減ります。最後の星を拾ったら中央の師匠に近づき、決定（既定は Z / East）で渡します。

## 最初に変更するところ

1. 開発者モードで **F10 → Layout** を開き、Run の `Star01` の X を −13 から 0 に変更します。**Save and restart** で星が中央寄りに移り、表示が **0 / 8** のままなら成功です。
2. ランチャーに戻り、**ToyKit Gear → Asset Designer → キャラクター** で StarRelayGear の Master を開きます。Behavior Designer の Greeting で注視時間 `duration` を 1.5 秒から 3 秒に変更します。Play で標的を 3.5 以内に置き、左右に動かして確認します。4 より遠くへ離れてから近づくと再び出迎えます。確認後は 1.5 秒に戻します。

リポジトリ直下で起動するとソース側の作品データを編集します。`build` 内で起動するとコピー側が対象になります。コピー側だけに保存した変更は再ビルド時に上書きされることがあります。

## 9個目の星を追加する

1. **F10 → Layout** でマーカーを追加し、ID を `Star09`、グループを `Stars`、位置を X = −12、Y = 0、Z = −5 にします。ID は他のマーカーと重ならない名前にします。
2. **Save and restart** を実行し、開始時の表示が **0 / 9** になることを確認します。**8 / 9** では師匠がまだ現れず、最後の星で登場します。
3. [RunScene.h](Scenes/RunScene.h) の `OnLayoutLoaded` は `Stars` のマーカーから星を作ります。`UpdateStars` が全回収時に `StarRelayGear.AllStarsCollected` を送り、[Phases.json](KitGear/Scenes/Run/Phases.json) が `Deliver` に切り替えて師匠を登場させます。星の必要数を手入力する箇所はありません。

実習後は Star09 を削除し、Star01 の X を −13 に戻して保存します。

## コードを読む順番

磁石のボタンを押したときの処理をたどります。`KitGear` 内の JSON は設定を記録するファイル、Lua はキャラクターの動きを書くスクリプトです。

1. [Toby.json](KitGear/Characters/Toby.json) の `stateGraph` は `Courier` です。これは Toby の状態と行動の組み合わせに付けた名前です。
2. [StateGraphs/Courier.json](KitGear/StateGraphs/Courier.json) の `Field` は、Lua の `StarRelayGear.Courier` を使います。
3. [Courier.lua](KitGear/Scripts/Behaviors/Courier.lua) の `input:pressed("North")` から `StarRelayGear.Magnet` を要求します。キーボードでは V がこの入力に対応します。
4. [Toby.json](KitGear/Characters/Toby.json) の `ApplyEffect` が [RunScene.h](Scenes/RunScene.h) の `StarRelay.Pulse` を呼びます。ゲージが満タンなら磁石が発動します。

## 編集した内容の保存先

| 変更する内容 | Gear 版の編集先 |
|---|---|
| Toby のネームボードと師匠の外見 | [Toby](KitGear/Characters/Toby.json) の `name`、[Master](KitGear/Characters/Master.json) |
| 星、トゲの経路、師匠の位置 | [Layout](KitGear/Scenes/Run/Layout.json) |
| 時刻、霧、BGM | [Environment](KitGear/Scenes/Run/Environment.json)、[Audio](KitGear/Scenes/Run/Audio.json) |
| スコアと磁石ゲージの位置・色 | [HUD](KitGear/HUDs/Run.json) |
| 移動、ジャンプ、磁石の入力 | [Courier](KitGear/StateGraphs/Courier.json) → [Courier.lua](KitGear/Scripts/Behaviors/Courier.lua) |
| 師匠の待機と出迎え | [Receptionist](KitGear/StateGraphs/Receptionist.json) → [Welcome.lua](KitGear/Scripts/Behaviors/Welcome.lua) |
| 星集めから配達への切り替え | [Events](KitGear/Events.json)、[Phases](KitGear/Scenes/Run/Phases.json) |

## 師匠を巡回させる

巡回を試すには Master の State Machine を [ReceptionistPatrol](KitGear/StateGraphs/ReceptionistPatrol.json) に変更します。[Patrol.lua](KitGear/Scripts/Behaviors/Patrol.lua) が配置地点からの往復を担当します。待機中も巡回中も出迎えが優先されます。試した後は `Receptionist` に戻してください。

## C++ が担当する部分

- [GameApp.cpp](GameApp.cpp) が Run と師匠の距離判定を登録します。開始シーンは [GameFlow.json](KitGear/GameFlow.json) の `initial` で選びます。
- [RunScene.h](Scenes/RunScene.h) が星の回収、トゲの判定、制限時間、磁石の効果、受け渡し、HUD の値を更新します。`PulseDurationSec` は効果時間（1.5秒）、`PulseCooldownSec` は発動から再使用までの時間（5秒）です。磁石は本編で確認します。
- [SceneChecks.h](Scenes/SceneChecks.h) が星のグループ、師匠の配置、HUD の ID を検査します。師匠が登場しないときは `Master` の `targetId` とフェーズの指定を確認します。

モデル、地形、効果音、フォントは ToyKit の標準素材を使います。配置や行動は Gear で保存した後に再起動し、C++ の変更は再ビルドして確認します。`KitGear/Generated` は API の出力先です。

## 検証する

```sh
cmake --build build/ninja-debug --target StarRelayGearSmoke LuaActionScan CharacterAPI -j 8
ctest --test-dir build/ninja-debug -R StarRelayGearAPIIndex --output-on-failure
python3 tools/Scripts/behavior_inventory.py --game StarRelayGear --character-api build/ninja-debug/CharacterAPI --scanner build/ninja-debug/LuaActionScan --output build/relay-gear-audit.json
(cd build/ninja-debug && ./StarRelayGearSmoke GL)
```

描画テストは仮想ゲームパッドで移動、ジャンプ、磁石、被弾、配達、再開、時間切れを確認します。Vulkan 環境では GL を VK に変更します。
