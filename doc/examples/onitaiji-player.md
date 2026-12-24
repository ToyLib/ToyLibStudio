# OniTaiji の Player を実装する

[Player を作る二つの方法](../toykit/create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

## Momotaro を生成する

[FieldSceneBase](../../Game/OniTaiji/src/FieldSceneBase.cpp) はレイアウトから [Momotaro](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) を生成する。キャラクター定義にモーションを保存し、ステートマシンの割り当てはゲーム側で管理する。状態と遷移は [Momotaro::RegisterStates](../../Game/OniTaiji/src/Momotaro.cpp) で編集する。

[GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp) のコンストラクタが `Register<onitaiji::Momotaro>()` を呼ぶ。C++ のモジュール名は Momotaro で、キャラクター ID とグラフ ID はともに `Momotaro` を使う。[Momotaro](../../Game/OniTaiji/src/Momotaro.h) は [CharacterModule](../../ToyKit/include/KitCharacter/CharacterModule.h) を継承し、[Momotaro.cpp](../../Game/OniTaiji/src/Momotaro.cpp) で Action、Behavior、遷移条件を定義する。[ResidentActions](../../ToyKit/include/KitCharacter/ResidentActions.h) が個体ごとに MomotaroState を作る。シーンは MP と共有クールダウンを読み取り専用の弱参照で取得し、HP は Character から読む。HP 未設定なら HP ゲージだけが非表示になり、MP と魔法の待ち時間は表示を続ける。Lua を割り当てたステートでは個別の Lua 環境を使う。

## ステートマシンの原本

MomotaroStateMachine は [PlayerStateMachine](../../ToyKit/include/KitCharacter/StateMachinePresets.h) を継承する。MomotaroStateMachine の Configure で探索と戦闘の Behavior だけを変更し、Momotaro::RegisterStates から `StateMachine<MomotaroStateMachine>("Momotaro").AssignTo("Momotaro");` で登録する。会話の割り込みと復帰、死亡時のリセットは Kit の標準構成を使う。初期状態は Field。Field と Battle は MomotaroField と MomotaroBattle、Dialogue と Dead は ToyKit.Inactive を使う。標準構成では `KitGear/StateGraphs/Momotaro.json` は不要。Momotaro の Lua 版は Designer で切り替えるための候補として残している。

AssignTo の引数はキャラクター ID。Character JSON の stateGraph は省略する。Designer の Graph は閲覧専用で、**Save overrides** は `KitGear/BehaviorOverrides/Momotaro.json` に変更した Behavior とパラメーターだけを保存する。例えば Battle を同じ ID の Lua 版へ切り替えると、Battle の implementation だけが差分になる。原本に戻すには **More → Reset overrides** の後、**Save overrides** を押す。

## 入力から Action を選ぶ

Field と Battle の C++ 版は [MomotaroBehavior.h](../../Game/OniTaiji/src/MomotaroBehavior.h) に宣言し、[MomotaroBehavior.cpp](../../Game/OniTaiji/src/MomotaroBehavior.cpp) にそれぞれの入力処理を実装する。Behavior Designer でステートごとに Lua 版に切り替えられる。

| 入力 | 要求する Action |
| --- | --- |
| 移動、A | ToyKit.Move、ToyKit.Jump |
| L1 / R1、B 単独 | ToyKit.SelectTarget、ToyKit.ReleaseTarget |
| L2 + X | OniTaiji.Momotaro.Heal |
| L2 + B | ToyKit.Melee |
| L2 + Y | ToyKit.FireProjectile |

Momotaro は L2 を技の組み合わせに使う。L1 / R1 の対象選択は B や L2 の入力を解釈せず、攻撃中は対象を維持する。B 単独の解除はヒットストップ中も受け付ける。

技の同時押しは回復、剣、火球の順に一つを選ぶ。剣と火球は標的が必要。ロックすると Battle、解除すると Field に移る。技の開始に伴う自動ロックで自身の攻撃を中断しないよう、継続技が終了するまでこの遷移を待つ。会話中は Dialogue に入り、終了時に直前の状態に戻る。死亡時は履歴を破棄して Dead に入る。

## 技を変更する

近接攻撃は [ToyKit.Melee](../../ToyKit/src/KitCharacter/EnemyRuntime.cpp) が実行する。[Momotaro.cpp](../../Game/OniTaiji/src/Momotaro.cpp) の `BindSword` はキャラクター ID が Momotaro のプレイヤーに剣の設定を適用する。判定は攻撃クリップの進捗 30% 以上 55% 未満で、最大 2.5 m 踏み込む。剣の軌跡と振り音は開始時に有効になり、命中ごとに効果音と SwordHit ライトを発動する。命中通知の購読は一振りの終了または中断で解除される。

| 実装 | モーション | 消費 MP | 共有の待ち時間 | 効果 |
| --- | --- | ---: | ---: | --- |
| ToyKit.Melee / BindSword | Momotaro の attack | 0 | 魔法から独立 | 踏み込み、命中時に 0.08 秒停止 |
| FireAction | 15 | 10 | 2 秒 | OrbitVolley（速度 5、8 発、各弾ダメージ 6） |
| HealAction | 14 | 25 | 4 秒 | HP を最大 30 回復 |

1. ActionController が要求と競合を検査する。[AttackAction](../../ToyKit/include/KitCharacter/AttackAction.h) は標的が必要ならロックし、攻撃モーションを開始する。MagicAction は成功時だけ MP と待ち時間を確定する。
2. CharacterCombat が判定期間を管理する。対応クリップの発動通知を受けた Action が次の更新で一度だけ OnActivate を実行する。発動前の被弾や会話、死亡で中断した場合は予約を破棄する。
3. MomotaroState は発射済みの弾と回復演出を状態遷移後も更新する。MP は最大 100、生存中は毎秒 4 回復する。ゲームの一時停止中は常駐処理も止まる。

### 技を追加する

1. 剣技は `toy::kit::PlayerAttack<MomotaroState>`、共有 MP を使う魔法は `MomotaroMagic` を継承する。`Id()`、`Description()`、`Motion()` を override し、魔法なら `Cost()` と `CooldownSeconds()` も指定する。開始時の処理は `OnStarted()`、発動時の効果は `OnActivate()` に書く。
2. `Momotaro::RegisterActions()` に `Action<新しい技の型>();` を一行追加する。個体のデータは `State()` で参照する。登録時は個体がないので、コンストラクタや ID、説明の取得中に State を読まない。
3. [MomotaroBehavior.h](../../Game/OniTaiji/src/MomotaroBehavior.h) の `MomotaroBehavior::RequiredActions()` に技の ID を追加する。入力条件は使うステートの C++ と Lua のそれぞれに書く。

公開する ID や説明が変わった場合はビルド済みの `build/CharacterAPI OniTaiji Game/OniTaiji/KitGear/Generated --write` で一覧を更新する。

## 動作確認

通常構成で OniTaiji と StarRelay をビルド対象に含める。ローカルで Game/ActiveGames.txt を使う場合は両方の ID を一行ずつ書く。

```sh
cmake --build build --target GameApp GameplaySmoke GenerateOniTaijiAPI
(cd build && ./GameplaySmoke GL)
python3 tests/Smoke/character_workflow.py build/GameplaySmoke GL
```

GL を VK に変更すると Vulkan で同じ手順を確認できる。保存テストは一時コピーを使う。
