# ToyKit Gear でゲームを作る

[総合目次](../README.md) · [セットアップ](../setup/README.md) · [ToyKit API](../reference/toykit/README.md)

最初の作品は **15 秒で NPC に話しかけるゲーム** です。最初の 2 章は C++ を書かずに進められます。RAW の履修も不要です。

| 順 | 手を動かす章 | ゴール |
|---|---|---|
| 1 | [MyGame を作る](starter.md) | 起動、クリア、時間切れを試す |
| 2 | [Scene Editor で遊びを変える](layout.md) | NPC を移動し、保存して再起動 |
| 3 | [Designer で演出を足す](designers/README.md) | 見た目や音、会話を組み合わせる |
| 4 | [C++ でルールを変える](customize.md) | 制限時間と判定距離を調整する |

## 作品ごとの編集方法

[Star Relay の比較実習](../examples/star-relay.md) では、同じゲームを3つの方法で編集します。[ランチャー](../setup/launcher.md)で作品 ID と表示を確認してください。

| 表示 | 作品例 | 配置を変える場所 |
|---|---|---|
| バッジなし | [StarRelayRaw](../../Game/StarRelayRaw/README.md) | [GameApp.cpp](../../Game/StarRelayRaw/GameApp.cpp) の `locations` と [Round.h](../../Game/StarRelayRaw/Round.h) の `StarCount` で配置と個数を指定します。 |
| Gear | [StarRelayGear](../../Game/StarRelayGear/README.md) | 開発者モードで起動し、[F10 → Layout](layout.md) で編集します。保存先は `KitGear/Scenes/Run/Layout.json` です。 |
| ToyKit | [StarRelay](../../Game/StarRelay/README.md) | [RunScene.cpp](../../Game/StarRelay/Scenes/RunScene.cpp) の `MakeRunLayout` を変更して再ビルドします。 |

StarRelay は C++ で各 Desc を作ります。初期値は [Desc と作品の既定値](../reference/toykit/10-kit-defaults.md) で確認できます。

## 師匠がこちらを向く時間を変える

[Delivery.cpp](../../Game/StarRelay/Scenes/Delivery.cpp) の `WelcomeBehavior` で `1.5f` を `3.f` に変えて再ビルドします。星をすべて集めて中央に登場した師匠に近づき、横に移動して、向きを変えてくれる時間を比べてみてください。

Gear 版では [Master の Greeting](designers/character.md) で `duration` を 1.5 秒から 3 秒に変更して保存します。[Welcome.lua](../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Welcome.lua) がこの秒数を読み取ります。

## 目的別の補講

- [Player を作る二つの方法](create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

- [Phase 8　Agent の状態と Behavior の設計案](agent-state-design.md) で Character Designer への統合手順を確認する。
- [Lua API リファレンス](lua-api-reference.md) で C++ API と Lua Utilities の使い方を調べ、[9つのケーススタディ](lua-api-reference.md#ケーススタディ)を試せます。
- [はじめての Behavior 制作](behavior-guide.md) で、注視する NPC を作りながら判断と Action の組み合わせを学べます。
- [Action 一覧](action-presets.md) と [プリセットと ID の分離案](action-preset-design.md) で現行の登録条件と次期設計を確認できます。
- [標準 Lua Behavior ライブラリ](behavior-library.md) で動作、利用条件、必要な Action を比較できます。
- [Lua テンプレート](designers/character.md#lua-テンプレートから作る) から独自の Behavior を作成できます。
- [Lua Utilities](lua-utilities.md) で時間管理、乱数、距離判定、Action の終了待ちを共通化できます。
- [Lua Behavior](lua-behavior.md) で Lua からキャラクターの動作を指示する方法を学ぶ。
- [Signal Tap](signal-tap.md) で GameFlow の遷移を小さなコードから学ぶ。
- [C++ でシーンと進行を組む](cpp-scene-api.md) で配置、フェーズ、会話の API を確認する。
- [シーン内のフェーズ遷移](phases.md) で敵の撃破数に応じて NPC を登場させる。
- [フィールド](field.md)・[キャラクター](character-workflow.md)・[標準素材](standard-assets.md) を調べる。
- [シーン構成](architecture.md)・[Actor の寿命](actor-lifecycle.md)・[Prefab](prefab.md) を確認する。
- [UI](ui.md)・[ポストエフェクト](post-effects.md) を追加する。
