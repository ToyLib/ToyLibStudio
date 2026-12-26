# Star Relay Gear

Toby を操作し、25 秒以内に星をすべて集めて師匠に渡す。[ToyKit の C++ 版](../StarRelay/README.md) と遊び方を揃え、配置や動作を Gear で編集できるようにしたサンプル。

## 起動する

[ランチャーの作品選択](../../doc/setup/launcher.md) で `StarRelayGear` を選び、リポジトリ直下で実行する。比較するときは `StarRelay` と `StarRelayRaw` も選ぶ。

```sh
cmake -S . -B build
cmake --build build --target PrepareRun -j 8
./build/GameApp --game StarRelayGear
```

矢印キーか左スティックで移動し、A でジャンプ、Y で磁石と無敵を発動する。トゲに触れると残り時間が 3 秒減る。最後の星を拾ったら中央の師匠に近づき、A で渡す。

## まず二か所を変えてみる

1. 開発者モードで **F10 → Layout** を開き、Run の `Star01` を移動する。星を増やす場合は新しい ID のマーカーを `Stars` グループに追加する。保存してやり直すと HUD の分母と師匠の登場条件が一緒に変わる。
2. **Asset Designer → キャラクター** で StarRelayGear の Master を開く。Behavior Designer の Greeting で注視時間 `duration` を 1.5 秒から 3 秒に変更する。Play で標的を 3.5 以内に置き、左右に動かして確認する。4 より遠くへ離れてから近づくと再び出迎える。

リポジトリ直下で起動するとソース側の作品データを編集する。`build` 内で起動するとコピー側が対象になる。コピー側だけに保存した変更は再ビルド時に上書きされることがある。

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

巡回を試すには Master の State Machine を [ReceptionistPatrol](KitGear/StateGraphs/ReceptionistPatrol.json) に変更する。[Patrol.lua](KitGear/Scripts/Behaviors/Patrol.lua) が配置地点からの往復を担当する。待機中も巡回中も出迎えが優先される。初期設定は Receptionist。

## C++ が担当する部分

[GameApp.cpp](GameApp.cpp) は Gear のデータをマウントし、[GameFlow](KitGear/GameFlow.json) の Run、磁石の Action、距離の判定条件を登録する。全回収時に `StarRelayGear.AllStarsCollected` を発行し、Phases の Deliver で `targetId` が Master の NPC を出現させる。

星の回収、トゲの判定、制限時間、磁石の効果、受け渡し、HUD の値の更新は両版共通の [RelayScene.h](../StarRelay/Scenes/RelayScene.h) にある。磁石の効果は本編で確認する。

## 検証する

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target StarRelayGearSmoke LuaActionScan CharacterAPI -j 8
ctest --test-dir build -R StarRelayGearAPIIndex --output-on-failure
python3 tools/Scripts/behavior_inventory.py --game StarRelayGear --scanner build/LuaActionScan --output build/relay-gear-audit.json
(cd build && ./StarRelayGearSmoke GL)
```

描画テストは仮想ゲームパッドで移動、ジャンプ、磁石、被弾、配達、再開、時間切れを確認する。Vulkan 環境では GL を VK に変更する。
