# OniTaiji の NPC と Enemy を編集する

キャラクター定義から StateGraph、各 State の Behavior 定義、Lua の順にたどる。ゲーム固有の [Scripts](../../Game/OniTaiji/KitGear/Scripts/Behaviors) はキャラクター名と State 名で探す。標準の [プリセット](../../ToyKit/Assets/Behaviors) は State ごとにパラメーターを設定する。

| キャラクター | 通常時の判断 | 切り替え |
|---|---|---|
| Master | [WatchRoute](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Master_Roam.lua) で巡回し、プレイヤーを見る | 会話中は [Dialogue](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Master_Dialogue.lua)、終了後に巡回へ戻る |
| Noriko | [Avoid](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) で逃げて振り返る | 会話中は [Dialogue](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Dialogue.lua) |
| Cactoro | [C++ の Patrol](../../Game/OniTaiji/src/Cactoro.cpp) で歩行と待機を繰り返す | 発見・被弾で戦闘 |
| Bunny | [Skittish](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Bunny_Roam.lua) で自由移動し、警戒時は逃げる | 被弾で戦闘 |
| Dino・Orc | [Idle](../../ToyKit/Assets/Behaviors/Idle.lua) で待機 | 発見・被弾で戦闘 |
| Ninja | [FollowLeader](../../ToyKit/Assets/Behaviors/FollowLeader.lua) でリーダーを追う | 敵を発見すると戦闘。離れすぎたら合流を優先 |

敵4種と Ninja はそれぞれ専用の Battle を持つ。Bunny、Dino、Orc は帰還時に [ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) を使う。Orc だけ攻撃間隔を変えるなら [Orc.json](../../Game/OniTaiji/KitGear/Characters/Orc.json) の combat.personality.attackCooldownSec を調整する。Orc の戦闘判断は [Orc_Battle.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Orc_Battle.lua) で変更する。Dino と Orc は別々の StateGraph を使う。

## Cactoro で Agent の判定を追う

[GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp) が [Cactoro.h](../../Game/OniTaiji/src/Cactoro.h) のモジュールを登録する。[Cactoro.cpp](../../Game/OniTaiji/src/Cactoro.cpp) は末尾の RegisterStates → CactoroStateMachine::Define → 各 Behavior の順に読むと、どの状態で何が動くか分かる。初期構成は全状態が C++。巡回の設定項目には Wander のパラメーター定義を再利用する。

| 現在 | Agent が調べるもの | 次の状態 |
|---|---|---|
| Patrol | ToyKit.Attacked または ToyKit.TargetSeen | Battle |
| Battle | ToyKit.TargetLost | Return |
| Return | Event:Cactoro.Arrived | Patrol |
| 全状態 | ToyKit.Defeated | Dead に Reset |

1. **Character Designer → Cactoro → Open Behavior Designer → Graph** で接続を見る。構造を変える場所は Define。巡回半径や攻撃間隔は Inspector から調整して **Save overrides** で保存できる。
2. **Play** で標的を正面に置き、敵が追いかけてから標的を遠ざける。ReturnHome::Tick が Kit の ReturnHome を要求する。出現地点との水平距離が 0.1 m 以内になると、同じ関数が `ctx.Emit(arrived)` を呼ぶ。
3. [CharacterRuntime::Advance](../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) の次の判定で RuleBasedAgent::Decide が `From("Return").OnEvent(arrived, "Patrol")` の規則を選び、CharacterStateMachine::Apply が切り替える。履歴の Reason が `Event:Cactoro.Arrived` になる。死亡が同時に成立した場合は Reset が優先される。
4. ブレークポイントを置くなら ReturnHome::Tick の Emit、Decide の return、Apply の順。戦闘中の Chase や Strafe は Battle 内の判断なので、この遷移履歴には出ない。

[Designer でイベントを設定する](../toykit/designers/character.md)

## 旧 Agent 実装の参考資料

以下は移行前の例。現行の編集には上の対応表を使う。現行の NPC は `CharacterRuntime` で動く。


Cactoro・Bunny・Dino・Orc はすべて `Agent<Character>`。見た目や当たり判定は
`CharacterCreateInfo`、行動の順序と判断条件は Behavior、配置と毎フレームの更新は Scene が担当する。

| 作りたいもの | 最初に見る場所 |
|---|---|
| 既存の敵を追加したい | [Field/Layout.json](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json) の `points` |
| 雪原の敵を追加したい | [Snow/Layout.json](../../Game/OniTaiji/KitGear/Scenes/Snow/Layout.json) の `points` |
| 見つけたら攻撃する敵 | [FieldEnemies.cpp](character-factories/FieldEnemies.cpp) の `MakeCactoro` |
| 普段は逃げ、被弾したら反撃する敵 | [FieldEnemies.cpp](character-factories/FieldEnemies.cpp) の `MakeBunny` |
| 行動の順番や確率を変えたい | [Routines.cpp](../../ToyKit/src/KitCharacter/Routines.cpp) の `AddRoamingPattern` と [CombatBehavior.cpp](../../ToyKit/src/KitCharacter/Behavior/CombatBehavior.cpp) |
| 新しい動きを作りたい | [IAction.h](../../ToyKit/include/KitBehavior/IAction.h) と [CompositeBehavior.h](../../ToyKit/include/KitBehavior/CompositeBehavior.h) |

各生成関数のコメントに、コードだけで定義する例がある。[ToyKit Character Designer](../toykit/designers/character.md) で保存したJSONは [KitCharacter](../reference/toykit/05-kit-character.md) が読み込む。標準の動き方は JSON の behavior で指定する。

ゲーム側の実装は [JSON から敵・NPC を組み立てて配置する](../reference/toykit/05-kit-character.md#from-json) で、Cactoroと Noriko の生成関数を例に説明している。

## F5 で索敵範囲を確認する

開発者モードを有効にして通常フィールドか雪原で **F5** を押すと、敵・NPC の視界とプレイヤーのロックオンセンサーが表示される。緑の扇形は視野角と最大距離、中心線は正面、黄色の円は視野角の外でも検知する近距離範囲を示す。Character Designer と同じく水平・垂直の断面を描く。遮蔽物による視線の判定は線に反映されない。もう一度 **F5** を押すと消える。

## 1. まず既存の NPC を配置する

[通常フィールド](../../Game/OniTaiji/src/FieldScene.cpp) と[雪原](../../Game/OniTaiji/src/SnowScene.cpp) はどちらも KitGear/Characters 以下の NPC と Enemy を自動登録する。
配置はシーンの JSON の `spawners` に種類別に指定する。

```json
{ "type": "Cactoro", "respawnDelaySec": 15, "points": [{ "onTop": true, "position": [8, 0, 18] }] }
```

[FieldSceneBase](../../Game/OniTaiji/src/FieldSceneBase.cpp) が難易度を適用し、[ToyKit](../../ToyKit/src/KitScene/SceneCharacters.cpp) が各地点の地面の高さを求めて登録済みの生成関数を呼ぶ。

通常フィールドと雪原では `MakeEnemyFactory(path, EnemyTargeting::PlayerTeam)` を使う。待機・徘徊・帰還中は、視界にいる Player と Ninja のうち現在の対象を優先し、対象がいなければ `targeting.policy` に従って選ぶ（既定は最寄り）。戦闘・逃走中は視界から外れても追跡や逃走を続け、撃破・退場・距離超過で通常行動に戻って再索敵する。

Bunny は発見時には逃走または警戒し、被弾してから反撃する。Noriko の逃走対象は引き続き Player のみ。

Ninja は HP が 0 になると攻撃判定を閉じて死亡モーションに入り、敵の索敵対象から外れる。退場後は本体の衝突判定と更新を停止する。シーン編集用の参照を保つため本体はシーンが所有し、同じシーン内では自動復活しない。

敵は HP が減ると、次の AI 更新で直近の攻撃者を確認する。近接攻撃なら本人、FireBall なら発射者が活動中で戦闘終了距離内にいれば、視界外からの攻撃にも反撃する。反撃先を変更した後は AI 更新時間で `targeting.switchCooldownSec` 秒間（既定 1.5 秒）、別の相手から攻撃されても対象を維持する。対象の撃破・退場・距離超過でこの制限は解除される。攻撃者を指定しない `ReceiveHit` では、Bunny は現在の相手、対象がいなければ Player を追う。

## 2. 既存の行動で新しい敵を作る

1. Character Designer で [Bunny.json](../../Game/OniTaiji/KitGear/Characters/Bunny.json) を選び、名前を「斥候」にする。Behavior Designer の Roam → State parameters で逃走速度などの数値を調整する。
2. **Save As** で ID に `Scout` を指定し、`Game/OniTaiji/KitGear/Characters/Scout.json` に複製する。
3. Role が Enemy であることを確認し、ゲームの **F10 → Layout → Refresh Assets** で候補を更新する。
4. **+ Spawn** から Scout を選び、座標を調整して **Save JSON + restart** で保存する。

**モデルを替えるとき**は、Cactoro と Bunny が共有する Death=0、HitReact=2、Idle=3、Punch=8、Run=9、Walk=10 を照合する。
被弾・死亡・歩行も含め、各クリップは Character Designer の Animation タブまたは `MotionDesc` でモデルごとに指定する。
向きは Actor の +Z が前方。見た目が逆向きなら `yawOffsetDeg` を確認する。

## 3. 行動と遷移を組み立てる

`Agent` が Behavior の `OnStart` を呼ぶ時点で初期位置が決まり、`CompositeBehavior` はそこを
`homePosition` として記録する。行動は生成前にすべて登録しておく。
次の例は待機と観察を交互に行う、独立した最小構成。攻撃や被弾の共通処理が必要なら、
`CreateEnemy` の第5引数に独自の Behavior を返す関数を渡す。

```cpp
#include "ToyKit.h"

namespace onitaiji {

std::unique_ptr<toy::kit::IBehavior> MakeLookout(toy::kit::Prefab* target)
{
    using namespace toy::kit;
    enum class State { Wait, Watch };
    auto ai = std::make_unique<CompositeBehavior<State>>(State::Wait);
    ai->SetTarget(target);
    ai->AddAction(State::Wait, std::make_unique<IdleAction>(3, 0.3f));
    ai->AddAction(State::Watch, std::make_unique<ObserveAction>(3, 0.3f, 15.0f), 1.0f, 2.0f);
    ai->AddTransition(State::Wait, State::Watch, [](const ActionContext& ctx)
    {
        return ctx.target && ctx.body.CanSee(*ctx.target);
    });
    ai->AddTransition(State::Watch, State::Wait, [](const ActionContext& ctx)
    {
        return !ctx.target || ctx.TargetDistance() > 15.0f || ctx.elapsedTime >= ctx.duration;
    });
    return ai;
}

} // namespace onitaiji
```

- **行動** — `IAction::OnEnter` でモーションや目的地を決め、`OnUpdate` で毎フレーム移動し、`OnExit` で攻撃判定などを後始末する。新しい動きはこの3つのうち必要なものを実装する。
- **時間** — `AddAction` の末尾2引数は秒単位の最小・最大時間。入場ごとに抽選し、`ctx.duration` に入る。時間切れの遷移は明示する。最大時間が0以下なら `duration` は0になる。
- **優先順位** — 行動更新後に登録順で判定し、最初に成立した遷移を次のAI更新の先頭で実行する。対象消失や接近への反応を、通常の時間切れより先に登録する。
- **確率** — `AddChoice(from, first, second, ready, firstChance)` は `ready` が成立したときに一度抽選する。確率は0〜1で指定し、外れたら `second` に移る。
- **割り込み** — `RequestState` は次の更新で入る状態を予約する。同じ状態への予約ではタイマーはリセットされない。通常更新より後の予約が優先される。
- **参照の寿命** — `ActionContext` はコールバック内で使う。Factory のローカル設定値をラムダから使う場合は値でキャプチャする。

汎用の動作は `KitBehavior/Actions/<クラス名>.h` から個別に読み込める。`ToyKit.h` には7種類すべてが含まれる。

| 汎用 Action | 主な役割 |
|---|---|
| [IdleAction](../../ToyKit/include/KitBehavior/Actions/IdleAction.h) | 待機に入るときに対象を向く |
| [ObserveAction](../../ToyKit/include/KitBehavior/Actions/ObserveAction.h) | 観察中は範囲内の対象を向き続ける |
| [ChaseAction](../../ToyKit/include/KitBehavior/Actions/ChaseAction.h) | 距離を詰め、間合いでは待機モーションに切り替える |
| [FleeAction](../../ToyKit/include/KitBehavior/Actions/FleeAction.h) | 対象に背を向けて逃げる |
| [WanderAction](../../ToyKit/include/KitBehavior/Actions/WanderAction.h) | 出現位置の周囲を歩く |
| [ReturnAction](../../ToyKit/include/KitBehavior/Actions/ReturnAction.h) | 出現位置へ戻る |
| [StrafeAction](../../ToyKit/include/KitBehavior/Actions/StrafeAction.h) | 対象との距離を保って回り込む |

キャラクター固有の2種類は、それぞれの Behavior の実装ファイル内で使う。

| 専用 Action | 主な役割 |
|---|---|
| [AttackAction](../../ToyKit/src/KitCharacter/Behavior/CombatBehavior.cpp) | Character の攻撃モーション、移動制限、攻撃コライダーを制御する |
| [FollowLeaderAction](../../ToyKit/src/KitCharacter/Companion.cpp) | リーダーとの距離に応じて追従と待機を切り替える |

## 4. Cactoro と Bunny の判断を追う

### Cactoro の戦闘

出現地点で1〜2秒待機し、半径4mの円周上にランダムに選んだ地点まで2〜3秒かけて歩く。到着後は待機と歩行を繰り返す。待機・歩行・帰還のどの状態でも、視界で発見すると追跡を開始する。追跡開始から1秒以上経ち、距離が4m以内なら攻撃を予約する。
次の更新で間合いから外れていた場合は追い直す。攻撃終了時に相手が8mより遠ければ追跡を優先する。

```mermaid
flowchart LR
    A[追跡] -->|間合い内| B[攻撃]
    B -->|相手が遠い| A
    B -->|離脱を選択| C[1.5秒離脱]
    B -->|横移動を選択| D[0.8秒横移動]
    C --> E[1秒観察]
    E -->|60%| D
    E -->|40%| A
    D --> A
```

離脱確率は通常55%、HPが40%以下なら90%。戦闘終了距離 `combat.disengageDistance` は Cactoro が 37.5m、Bunny が 30m。
[戦闘設定の既定値](../../ToyKit/include/KitCharacter/Behavior/CombatBehaviorDesc.h) と [Cactoro の設定](../../Game/OniTaiji/KitGear/Characters/Cactoro.json) を合わせて確認する。

### Bunny の逃走と反撃

| 場面 | 判断 |
|---|---|
| 平常時 | 1〜2秒待機し、出現位置から半径3mの円周上に目的地を選び、2〜3秒かけて歩く |
| 待機・徘徊中に発見 | 4m以内なら停止。4m超〜10mなら逃走。10m超では即逃走が通常70%、負傷時95%。残りは0.5〜1秒警戒 |
| 逃走後 | 1〜2.5秒走って振り返る。0.5〜2秒の観察後、4m超〜10mなら再逃走、15m超なら帰還。帰路で15m以内になると再び観察 |
| HPが減って生存 | その個体だけが `RequestState(Chase)` を予約。被弾から復帰した後、視界判定を待たず戦闘に入る |
| 戦闘中に30m以上離れる | `Return` を経由して元の場所へ戻る。次に発見したときは再び逃走型として判断する |

逃走速度や停止距離は [BehaviorData.h](../../ToyKit/include/KitCharacter/BehaviorData.h)、
警戒確率や帰還の距離は `AddRoamingPattern`、反撃開始時の戦闘の数値は Behavior Designer の Battle → State parametersで調整する。

### 非戦闘 NPC の Noriko

[Noriko.json](../../Game/OniTaiji/KitGear/Characters/Noriko.json) は両ステージで共有する。Noriko は `Agent<Character>` として生成し、シーンでは [IAgent](../../ToyKit/include/KitBehavior/IAgent.h) 経由で更新する。

- `CreateNPC` は地形用の判定だけを付ける。敵チームと被弾判定のフラグを持たないので、Player のロックオンや攻撃の対象にならない。
- [Noriko_Roam.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Noriko_Roam.lua) は待機中に5〜10秒の間隔で、おすわりと伸びを交互に行う。プレイヤーに気づくと休憩を中断して逃げる。
- 逃走中も含め、プレイヤーとの水平距離が2.3以内になると、相手に向き直って猫パンチを一度だけ出す。[Noriko.h](../../Game/OniTaiji/src/Noriko.h) が単発モーションの終了を確認してから逃走を再開する。攻撃判定はなく、距離が3.5以上に離れるまで連発しない。
- Role を NPC にして保存し、F10 の **Refresh Assets → + NPC** で追加する。独自の生成処理を登録する場合は [MakeNoriko](character-factories/FieldNPCs.cpp) を参照。

## 5. 被弾時の更新と動作確認

`MakeCombatAgent` は `OnDamaged()` を購読し、攻撃判定を閉じて HitReact または Death を再生する。
続いて0.08秒のヒットストップ、0.15秒で1.2mのノックバックを設定する。
`maxHp = 0` のキャラクターでは HP が減らず、この通知も発生しない。

`IScene::UpdateCharacters` では、`SpawnGroup` が Active の個体だけを対象にし、移動可能で単発モーション中でない場合に AI を進める。
AI の更新を止めている間も Actor 側でモーションとノックバックが進む。
死亡時は `PlayAnimationOnce(0, -1)` と `BeginDying()` で倒れた姿勢を保持し、フェード完了後に再出現の待ち時間が始まる。

| 確認する操作 | 期待する結果・見直す箇所 |
|---|---|
| 正面から近づく | 発見後に動く。反応しなければ `enableVision`、チームマスク、向き、対象の生存期間を確認 |
| Bunny を1体だけ攻撃する | 被弾した個体だけが追跡を始める。反撃しなければ `maxHp`、`C_HURTBOX`、`combat.trigger` の指定を確認 |
| 攻撃の直前に離れる | 間合い外なら追い直す。近づいても攻撃できなければ本体同士が押し合う距離と `attackRange` を比較 |
| HPを0にする | 死亡モーション後に移動を再開しない。上書きされる場合は Scene の更新条件を確認 |

関連資料は [プレイヤーの作り方](onitaiji-player.md) と [Signal のイベント一覧](../reference/toykit/prefab-signal.md)。
