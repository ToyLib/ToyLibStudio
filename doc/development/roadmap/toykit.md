# ToyKit の機能候補

[設計方針](../design/toykit.md) · [API リファレンス](../../reference/toykit/README.md)

## 既存機能で対応できる範囲

| 当初の課題 | 現在の入口 |
|---|---|
| シーンの終了と遷移 | [GameFlow](../design/gameflow-review.md) が終了、遷移、再挑戦を扱う。遷移表は [Game Flow Designer](../../toykit/designers/flow.md) で編集できる。 |
| 購読側が先に消える場合の解除 | [Signal](../../reference/toykit/04-kit-event.md) の `Subscribe()` で購読期間を管理する。 |
| シーンごとの配置データ | [Layout](../../toykit/layout.md) に地形や配置物、スポナーを保存できる。C++ で配置を組み立てる作品もある。 |
| 環境設定と UI | [SceneStage](../../toykit/architecture.md) と [HUD](../../reference/toykit/08-kit-hud.md) を使える。作品独自の表示や初期化はシーンに残る。 |
| 行動の共通化と Lua | [標準 Behavior](../../toykit/behavior-library.md) を利用できる。キャラクターのスクリプト再読み込みは [CharacterRuntime](../../../ToyKit/include/KitCharacter/CharacterRuntime.h) にある。 |
| 飛翔体と一時演出 | [KitGameplay/Projectile](../../reference/toykit/02-kit-prefab.md) が単発、弾幕、衝突判定のない演出を扱う。期限切れの個体の回収は所有者が行う。 |

## 次に検討すること

以下は検討候補で、実装順は未定。

- 複数シーンで時刻、BGM、画面効果を設定する例を比較し、省略時に前の値を引き継ぐ項目を整理する。
- 一時オブジェクトの所有者ごとに更新と回収の順序を比較する。寿命切れやシーン退出時の処理が共通する場合に、回収処理をまとめる。
- [飛翔体の当初計画](projectile-behavior.md) にある大量弾の比較では、弾数と軌道を揃え、個別制御と群制御の更新時間、Lua 呼び出し回数、メモリ使用量を測る。
