# ToyKit Studio でゲームを作る

[Player を作る二つの方法](create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

[総合目次](../README.md) · [セットアップ](../setup/README.md) · [ToyKit API](../reference/toykit/README.md)

最初の作品は **15 秒で師匠に話しかけるゲーム** です。最初の 2 章は C++ を書かずに進められます。RAW の履修も不要です。

| 順 | 手を動かす章 | ゴール |
|---|---|---|
| 1 | [MyGame を作る](starter.md) | 起動、クリア、時間切れを試す |
| 2 | [Scene Editor で遊びを変える](layout.md) | 師匠を移動し、保存して再起動 |
| 3 | [Designer で演出を足す](designers/README.md) | 見た目や音、会話を組み合わせる |
| 4 | [C++ でルールを変える](customize.md) | 制限時間と判定距離を調整する |

## 目的別の補講

- [Phase 8　Agent の状態と Behavior の設計案](agent-state-design.md) で Character Designer への統合手順を確認する。
- [Lua API の一覧と分担案](lua-api-design.md) で現行の呼び出し条件と設計案を確認する。
- [Lua Behavior](lua-behavior.md) で OniTaiji のプレイヤーの操作を変える。
- [Signal Tap](signal-tap.md) で GameFlow の遷移を小さなコードから学ぶ。
- [フィールド](field.md)・[キャラクター](character-workflow.md)・[標準素材](standard-assets.md) を調べる。
- [シーン構成](architecture.md)・[Actor の寿命](actor-lifecycle.md)・[Prefab](prefab.md) を確認する。
- [UI](ui.md)・[ポストエフェクト](post-effects.md) を追加する。
