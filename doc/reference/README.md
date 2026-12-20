# API リファレンス

[マニュアル総合目次](../README.md)

| やりたいこと | 機能から引く | 宣言元を探す |
|---|---|---|
| Actor を動かす、描く、音を出す | [ToyLib 全 13 章](toylib/README.md) | [ToyLib ヘッダー](toylib/headers.md) |
| シーン、人物、HUD、会話を組み立てる | [ToyKit 全 9 章](toykit/README.md) | [ToyKit ヘッダー](toykit/headers.md) |
| 手続き的な形や点群を生成する | [ToyGen](toygen/README.md) | [ToyGen ヘッダー](toygen/headers.md) |

## 迷ったときの分け方

- 操作を読み取れないときは [入力の配信](toylib/02-engine-runtime.md)、会話中だけ止まる場合は [UI の占有](toylib/11-ui.md) を確認します。
- モデルが出ないときは [マウント](toylib/03-asset.md)、NPC だけ出ない場合は [キャラクター定義](toykit/05-kit-character.md) を確認します。
- ゲーム内の物体の寿命は [Actor](toylib/01-engine-core.md)、通知先との関係は [Prefab と Signal](toykit/prefab-signal.md) を参照します。

完成コードを動かしたいときは [RAW](../toylib/README.md)・[ToyKit Gear](../toykit/README.md)・[AI 制作](../toygen/README.md) に戻ります。
