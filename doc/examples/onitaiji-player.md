# OniTaiji の Player を実装する

[Player を作る二つの方法](../toykit/create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

## Momotaro を生成する

[FieldScene](../../Game/OniTaiji/src/Field/FieldScene.cpp) がレイアウトから [Momotaro](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) を生成する。キャラクターの stateGraph が同名のグラフを参照する。

[GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp) が [Momotaro](../../Game/OniTaiji/src/Momotaro.cpp) の Action を登録する。[PlayerSkills](../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) が個体ごとにリソースと演出を管理し、HUD は MP と共有クールダウンを弱参照で読む。

## ステートマシンの原本

[Momotaro.json](../../Game/OniTaiji/KitGear/StateGraphs/Momotaro.json) を Behavior Designer で編集する。初期状態は Field。ロックと解除には ToyKit.TargetLocked と ToyKit.TargetReleased を使う。Dialogue と Dead は ToyKit.Inactive を使う。

## 入力から Action を選ぶ

[探索](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Field.lua) と [戦闘](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Battle.lua) の onInput が入力を解釈する。

| 入力 | 要求する Action | C++ 実装 |
| --- | --- | --- |
| 移動 | `ToyKit.Move` | [MoveAction.cpp](../../ToyKit/src/KitCharacter/Actions/Movement/MoveAction.cpp) |
| West（L2 押下中も可） | `ToyKit.Jump` | [JumpAction.cpp](../../ToyKit/src/KitCharacter/Actions/Movement/JumpAction.cpp) |
| L1 / R1 | `ToyKit.SelectTarget` | [SelectTargetAction.cpp](../../ToyKit/src/KitCharacter/Actions/Targeting/SelectTargetAction.cpp) |
| Cancel 単独 | `ToyKit.ReleaseTarget` | [ReleaseTargetAction.cpp](../../ToyKit/src/KitCharacter/Actions/Targeting/ReleaseTargetAction.cpp) |
| L2 + South | `OniTaiji.Momotaro.Heal` | [HealAction.h](../../ToyKit/include/KitCharacter/Actions/Combat/HealAction.h) |
| L2 + East | `ToyKit.Melee` | [MeleeAction.cpp](../../ToyKit/src/KitCharacter/Actions/Combat/MeleeAction.cpp) |
| L2 + North | `ToyKit.FireProjectile` | [FireProjectileAction.h](../../ToyKit/include/KitCharacter/Actions/Combat/FireProjectileAction.h) |

[RegisterActions.cpp](../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) で役割ごとの標準 Action を登録する。キャラクターに追加した技は [PlayerSkills::Bind](../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) で種類と実装を結び付ける。火球と回復のモーション・消費 MP・再使用時間は [CastAction.h](../../ToyKit/include/KitCharacter/Actions/Combat/CastAction.h) を参照。弾の生成処理 `Shoot()` は [FireProjectileAction.h](../../ToyKit/include/KitCharacter/Actions/Combat/FireProjectileAction.h) にある。

表の South・East・West・North は既定で下・右・左・上に対応する論理ボタン。決定とキャンセルの配置を変更しても技の位置は変わらない。

Momotaro は L2 を技の組み合わせに使う。L1 / R1 の対象選択は Cancel や L2 の入力を解釈せず、攻撃中は対象を維持する。Cancel 単独の解除はヒットストップ中も受け付ける。

Confirm 単独は会話・調査・決定に使う。North 単独で [魔法と持ち物のメニュー](../toykit/magic.md) を開く。L2 を押しながらの技の同時押しは回復、剣、火球の順に一つを選ぶ。剣と火球は標的が必要。ロックすると Battle、解除すると Field に移る。技の開始に伴う自動ロックで自身の攻撃を中断しないよう、継続技が終了するまでこの遷移を待つ。会話中は Dialogue に入り、終了時に直前の状態に戻る。死亡時は履歴を破棄して Dead に入る。

## 技を変更する

近接攻撃は [ToyKit.Melee](../../ToyKit/src/KitCharacter/Actions/Combat/MeleeAction.cpp) が実行する。[Momotaro.json](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) の `actionDefinitions` にある `ToyKit.Melee` が剣の動きと演出を指定する。判定は攻撃クリップの進捗 30% 以上 55% 未満で、最大 2.5 m 踏み込む。剣の軌跡と振り音は開始時に有効になり、命中ごとに効果音と SwordHit ライトを発動する。命中通知の購読は一振りの終了または中断で解除される。

| 実装 | モーション | 消費 MP | 共有の待ち時間 | 効果 |
| --- | --- | ---: | ---: | --- |
| ToyKit.Melee | Momotaro の attack | 0 | 魔法から独立 | 踏み込み、命中時に 0.08 秒停止 |
| ToyKit.FireProjectile | 15 | 10 | 2 秒 | FireBall（速度 25、単発、ダメージ 6） |
| OniTaiji.Momotaro.Heal | 14 | 25 | 4 秒 | HP を最大 30 回復 |

1. ActionController が要求と競合を検査する。[AttackAction](../../ToyKit/include/KitCharacter/Actions/Combat/AttackAction.h) は標的が必要ならロックし、攻撃モーションを開始する。MagicAction は成功時だけ MP と待ち時間を確定する。
2. CharacterCombat が判定期間を管理する。対応クリップの発動通知を受けた Action が次の更新で一度だけ OnActivate を実行する。発動前の被弾や会話、死亡で中断した場合は予約を破棄する。
3. PlayerSkills は発射済みの弾と回復演出を状態遷移後も更新する。MP は最大 100、生存中は毎秒 4 回復する。ゲームの一時停止中は常駐処理も止まる。

### 技を追加する

1. Character Designer で Momotaro の **能力 → プレイヤーのアクション** を開く。種類を「回復」、ID を `OniTaiji.Momotaro.HighHeal` として追加する。
2. 「魔法に分類」を選び、名前を「大回復」とする。メニューでも使う場合は「メニューから使用可能」を有効にする。リソースを MP、消費量を 50、待ち時間を 8 秒、回復量を 80、詠唱モーション番号を 14、飛翔体 ID を Heal に設定する。発動開始比率を 0.35、終了比率を 0.55 にして保存する。
3. Behavior Designer で使用する状態の Lua に `ctx:request("OniTaiji.Momotaro.HighHeal")` を追加し、保存する。対応する宣言の `requiredActions` に同じ ID があることを確認する。MP を選んだ技は待ち時間も共有する。

近接攻撃、飛翔体発射、回復は同じ種類から複数作れる。単発と連射を使い分ける場合、別の ID で飛翔体発射のアクションを追加し、片方の「飛翔体ID」に `FireBall`、もう片方に `OrbitVolley` を選ぶ。Behavior では各アクションの ID を指定して呼び出す。同じ MP を使う技は待ち時間を共有する。新しい種類の技は C++ で実装して登録する。火球の命中判定、ダメージ、爆発、命中音、残留時間は [FireBall.json](../../Game/OniTaiji/KitGear/Projectiles/FireBall.json) の `impact` を [Projectile Designer](../../ToyKitGear/Apps/ProjectileDesigner/README.md) で編集する。

公開する ID や説明が変わった場合はビルド済みの `build/CharacterAPI Game/OniTaiji --write` で一覧を更新する。

## 動作確認

通常構成で OniTaiji と StarRelay をビルド対象に含める。ローカルで Game/ActiveGames.txt を使う場合は両方の ID を一行ずつ書く。

```sh
cmake --preset debug -B build/ninja-tests -DBUILD_TESTING=ON
cmake --build build/ninja-tests --target GameApp GameplaySmoke GenerateCharacterAPI
(cd build/ninja-tests && ./GameplaySmoke GL)
python3 tests/Smoke/character_workflow.py build/ninja-tests/GameplaySmoke GL
```

GL を VK に変更すると Vulkan で同じ手順を確認できる。保存テストは一時コピーを使う。
