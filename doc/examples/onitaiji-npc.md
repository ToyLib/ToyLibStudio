# OniTaiji の NPC と Enemy を編集する

キャラクター定義から StateGraph、各 State の Behavior 定義、Lua の順にたどる。ゲーム固有の [Scripts](../../Game/OniTaiji/KitGear/Scripts/Behaviors) はキャラクター名と State 名で探す。標準の [プリセット](../../ToyKit/Assets/Behaviors) は State ごとにパラメーターを設定する。

| キャラクター | 通常時の判断 | 切り替え |
|---|---|---|
| Master | [WatchRoute](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Master_Roam.lua) で巡回し、プレイヤーを見る | 会話中は [Dialogue](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Master_Dialogue.lua)、終了後に巡回へ戻る |
| Noriko | [Avoid](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) で待機中に座ったり伸びたりし、近づかれると猫パンチして逃げる | 会話中は [Dialogue](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Dialogue.lua) |
| Cactoro | [C++ の Patrol](../../Game/OniTaiji/src/Cactoro.cpp) で歩行と待機を繰り返す | 発見・被弾で戦闘 |
| Bunny | [Skittish](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Bunny_Roam.lua) で自由移動し、警戒時は逃げる | 被弾で戦闘 |
| Dino・Orc | [Idle](../../ToyKit/Assets/Behaviors/Idle.lua) で待機 | 発見・被弾で戦闘 |
| Ninja | [FollowLeader](../../ToyKit/Assets/Behaviors/FollowLeader.lua) でリーダーを追う | 敵を発見すると戦闘。離れすぎたら合流を優先 |

敵4種と Ninja はそれぞれ専用の Battle を持つ。Bunny、Dino、Orc は帰還時に [ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) を使う。Orc だけ攻撃間隔を変えるなら [Orc.json](../../Game/OniTaiji/KitGear/StateGraphs/Orc.json) の Battle の attackCooldownSec を調整する。Orc の戦闘判断は [Orc_Battle.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Orc_Battle.lua) で変更する。Dino と Orc は別々の StateGraph を使う。

## Cactoro で Agent の判定を追う

[GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp) が [Cactoro.h](../../Game/OniTaiji/src/Cactoro.h) のモジュールを登録する。[Cactoro.cpp](../../Game/OniTaiji/src/Cactoro.cpp) は末尾の RegisterStates → CactoroStateMachine::Define → 各 Behavior の順に読むと、どの状態で何が動くか分かる。初期構成は全状態が C++。巡回の設定項目には Wander のパラメーター定義を再利用する。

| 現在 | Agent が調べるもの | 次の状態 |
|---|---|---|
| Patrol | ToyKit.Attacked または ToyKit.TargetSeen | Battle |
| Battle | ToyKit.TargetLost | Return |
| Return | Event:Cactoro.Arrived | Patrol |
| 全状態 | ToyKit.Defeated | Dead に Reset |

1. **Character Designer → Cactoro → Open Behavior Designer → Graph** で接続を見る。構造を変える場所は Define。巡回半径や攻撃間隔は Inspector から調整して **Save overrides** で保存できる。
2. **Play** で標的を正面に置き、敵が追いかけてから標的を遠ざける。ReturnHome::Tick が Kit の ReturnHome を要求する。出現地点との水平距離が 0.1 m 以内になると、同じ関数が `ctx.EmitSignal(arrived)` を呼ぶ。
3. [CharacterRuntime::Advance](../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) の次の判定で RuleBasedAgent::Decide が `From("Return").OnEvent(arrived, "Patrol")` の規則を選び、CharacterStateMachine::Apply が切り替える。履歴の Reason が `Event:Cactoro.Arrived` になる。死亡が同時に成立した場合は Reset が優先される。
4. ブレークポイントを置くなら ReturnHome::Tick の EmitSignal、Decide の return、Apply の順。戦闘中の Chase や Strafe は Battle 内の判断なので、この遷移履歴には出ない。

[Designer でイベントを設定する](../toykit/designers/character.md)

## 標準 Behavior の実装を切り替える

1. CharacterDesigner で対象の State を開き、Preset から `ToyKit.Preset.Follow` を選ぶ。
2. **Implementation** を Lua または C++ に設定する。対象を 10 m 以上離すと走り、6 m 以内で歩き、2 m 以内で止まることを Play で確認する。
3. State の設定を保ったまま言語を切り替えて再生する。独自の判断を追加する場合は **Convert to Lua** でプロジェクトに複製する。

標準の追跡・警備・逃走には視界センサーが必要なものがある。対象を正面に置き、検知対象のチームと距離を確認する。巡回経路は本編とプレビューで同じ [PatrolRoute](../../ToyKit/include/KitCharacter/PatrolRoute.h) を使う。

[移動 Action と標準プリセット](../reference/toykit/03-kit-behavior.md) ・ [プレイヤーの作り方](onitaiji-player.md)

## 非戦闘 NPC の Noriko

[Noriko の StateGraph](../../Game/OniTaiji/KitGear/StateGraphs/Noriko.json) の Roam はゲーム固有の Lua を使う。待機中のしぐさ、猫パンチを出す距離、逃げるタイミングは [Noriko_Roam.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) を確認する。旋回速度は [キャラクター定義](../../Game/OniTaiji/KitGear/Characters/Noriko.json) の `turnSpeedDegPerSec` で調整できる。
