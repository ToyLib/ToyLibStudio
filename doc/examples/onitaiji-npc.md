# OniTaiji の NPC と Enemy を編集する

キャラクター定義から StateGraph、各 State の Behavior 定義、Lua の順にたどる。ゲーム固有の [Scripts](../../Game/OniTaiji/KitGear/Scripts/Behaviors) はキャラクター名と State 名で探す。標準の [プリセット](../../ToyKit/Assets/Behaviors) は State ごとにパラメーターを設定する。

| キャラクター | 通常時の判断 | 切り替え |
|---|---|---|
| Master | [PatrolOrWatch](../../ToyKit/Assets/Behaviors/PatrolOrWatch.lua) で巡回し、プレイヤーを見る | 会話中は [Dialogue](../../ToyKit/Assets/Behaviors/Dialogue.lua)、終了後に巡回へ戻る |
| Noriko | [Avoid](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) で待機中に座ったり伸びたりし、近づかれると猫パンチして逃げる | `playTalkMotion = 0` で会話中は [Dialogue](../../ToyKit/Assets/Behaviors/Dialogue.lua) |
| Cactoro | [Wander](../../ToyKit/Assets/Behaviors/Wander.lua) で歩行と待機を繰り返す | 発見・被弾で戦闘 |
| Bunny | [WanderAndFlee](../../ToyKit/Assets/Behaviors/WanderAndFlee.lua) で自由移動し、警戒時は逃げる | 被弾で戦闘 |
| Dino・Orc | [Idle](../../ToyKit/Assets/Behaviors/Idle.lua) で待機 | 発見・被弾で戦闘 |
| Ninja | [FollowLeader](../../ToyKit/Assets/Behaviors/FollowLeader.lua) でリーダーを追う | 敵を発見すると戦闘。離れすぎたら合流を優先 |

敵4種と Ninja は Battle で [AdaptiveMelee](../../ToyKit/Assets/Behaviors/AdaptiveMelee.lua) を共有する。Bunny、Dino、Orc は帰還時に [ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) を使う。Orc だけ攻撃間隔を変えるなら [Orc.json](../../Game/OniTaiji/KitGear/StateGraphs/Orc.json) の Battle の attackCooldownSec を調整する。Dino と Orc は別々の StateGraph を使う。

## 犬丸と翡翠の設定

[犬丸](../../Game/OniTaiji/KitGear/StateGraphs/Inumaru.json) と [仲間の犬丸](../../Game/OniTaiji/KitGear/StateGraphs/InumaruCompanion.json) は RushAndMelee を使い、仲間は `combo = 0` で迎撃する。突進速度、追尾、吹き飛ばしはキャラクター定義で設定する。

[翡翠](../../Game/OniTaiji/KitGear/StateGraphs/Hisui.json) と [仲間の翡翠](../../Game/OniTaiji/KitGear/StateGraphs/HisuiCompanion.json) は RangedAndMelee を使う。敵は距離 6〜12 で射撃し、仲間は `keepRange = 1` で距離 6〜10 を保つ。仲間の Follow は AerialFollow を使う。飛行速度と停止距離、短い停止での滞空時間、強制着地後の歩行時間は Follow で調整する。

## Cactoro で Agent の判定を追う

[Cactoro.json](../../Game/OniTaiji/KitGear/StateGraphs/Cactoro.json) に初期状態、遷移、巡回半径、戦闘パラメーターを設定する。[Battle](../../ToyKit/Assets/Behaviors/AdaptiveMelee.lua) が攻撃後の後退や横移動を選ぶ。

| 現在 | Agent が調べるもの | 次の状態 |
|---|---|---|
| Patrol | ToyKit.Attacked または ToyKit.TargetSeen | Battle |
| Battle | ToyKit.TargetLost | Return |
| Return | Cactoro.Arrived | Patrol |
| 全状態 | ToyKit.Defeated | Dead に Reset |

1. **Character Designer → Cactoro → Open Behavior Designer → Graph** で接続を見る。Inspector で巡回半径や攻撃間隔を調整する。
2. **Play** で標的を正面に置き、敵が追いかけてから標的を遠ざける。[ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) が ToyKit.ReturnHome を要求し、出現地点までの水平距離が 0.1 m 以内になると Cactoro.Arrived を自分に通知する。
3. 次の判定で Return から Patrol に戻り、履歴の Reason が Cactoro.Arrived になる。死亡が同時に成立した場合は Reset が優先される。

[Designer でイベントを設定する](../toykit/designers/character.md)

## 標準 Behavior の実装を切り替える

1. CharacterDesigner で対象の State を開き、Preset から `ToyKit.Preset.Follow` を選ぶ。
2. **Implementation** を Lua または C++ に設定する。対象を 10 m 以上離すと走り、6 m 以内で歩き、2 m 以内で止まることを Play で確認する。
3. State の設定を保ったまま言語を切り替えて再生する。独自の判断を追加する場合は **Convert to Lua** でプロジェクトに複製する。

標準の追跡・警備・逃走には視界センサーが必要なものがある。対象を正面に置き、検知対象のチームと距離を確認する。巡回経路は本編とプレビューで同じ [PatrolRoute](../../ToyKit/include/KitCharacter/Behavior/PatrolRoute.h) を使う。

[移動 Action と標準プリセット](../reference/toykit/03-kit-behavior.md) ・ [プレイヤーの作り方](onitaiji-player.md)

## 非戦闘 NPC の Noriko

[Noriko の StateGraph](../../Game/OniTaiji/KitGear/StateGraphs/Noriko.json) の Roam はゲーム固有の Lua を使う。待機中は [IdleVariation](../../ToyKit/Assets/Scripts/Utilities/IdleVariation.lua) が5〜10秒間隔で RestSit と RestStretch を交互に実行する。接近時は休憩を中断し、Threaten で猫パンチを再生する。3つの動作はキャラクター側の固定 PlayMotion に割り当てている。猫パンチを出す距離と逃げるタイミングは [Noriko_Roam.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) を確認する。旋回速度は [キャラクター定義](../../Game/OniTaiji/KitGear/Characters/Noriko.json) の `turnSpeedDegPerSec` で調整できる。
