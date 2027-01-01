# 第3章 KitGameplay/Agent

[ToyKit API リファレンス目次](README.md)

`Agent<TPrefab>` は、Prefab と `IBehavior` を一組として所有します。同じ Prefab の見た目と構成を使いながら、個体ごとに行動を差し替えられます。

`IAgent` は身体の型に依存せずに更新・入力・身体へのアクセスを行う共通インターフェースです。`IAgent` 経由の `GetBody()` は `Prefab&`、`Agent<TPrefab>` 経由では `TPrefab&` を返します。行動が不要なら `nullptr` を渡せます。

単一の行動には `Agent<TPrefab>`、StateGraph で複数の行動を切り替えるキャラクターには `CharacterRuntime` を使います。独自の Agent も `TypedAgent<TPrefab>` を継承すれば、シーンの `SetPlayer(std::move(player))` に渡せます。

| API | 挙動 |
|---|---|
| `Agent<TPrefab>(app, behavior, args...)` | Prefab と Behavior を組み立て、本体がアクティブになったときに一度だけ `OnStart()` を呼びます。 |
| `MakeAgent(app, bodyDesc, behavior, position, rotation)` | `Agent<Character>` を生成し、初期位置と回転を適用してから行動を開始します。回転は省略できます。 |
| `Agent::Stop()` | 以後の入力・更新・衝突通知を停止します。 |
| `Agent::Update(dt)` / `ProcessInput(input)` | 呼び出し元のシーンなどからフレーム更新や入力を Behavior へ渡します。 |
| `GetBody()` / `GetBehavior()` | 所有する Prefab と Behavior にアクセスします。 |
| `IBehavior::OnStart(body)` / `OnUpdate(body, dt)` / `OnInput(body, input)` / `OnCollision(body, event)` | 独自の行動の初期化・更新・入力・衝突処理を実装します。 |

個別にヘッダーを読み込む場合、初期配置には [KitGameplay/Agent/AgentPlacement.h](../../../ToyKit/include/KitGameplay/Agent/AgentPlacement.h)、キャラクター専用の `MakeAgent` には [KitCharacter/MakeAgent.h](../../../ToyKit/include/KitCharacter/MakeAgent.h) を使います。

## StateGraph と移動 Action

NPC・Enemy・Companion では、StateGraph が状態を選び、Behavior が Action を要求します。[追跡](../../../ToyKit/src/KitCharacter/Actions/Navigation/ChaseAction.cpp) や [間合い調整](../../../ToyKit/src/KitCharacter/Actions/Navigation/AdjustDistanceAction.cpp) などの移動 Action は距離や方向、再生クリップを決め、Character と MovementUtil 経由で AgentMoveComponent に移動と旋回を指示します。旋回速度はキャラクターの `turnSpeedDegPerSec` で調整します。

[標準プリセット](../../../ToyKit/Assets/Behaviors) は JSON の `defaults`・`fields`・`requiredActions` を [C++](../../../ToyKit/src/KitCharacter/Behavior/PresetBehaviors.cpp) と Lua で共有します。両方を提供する宣言は `native: true` を指定し、同名の Lua ファイルと C++ の生成関数を用意します。CharacterDesigner で State の **Implementation** を切り替えると、Behavior ID とパラメーターを保持したまま実装を選べます。乱数を使う行動では抽選結果が異なることがあります。

| Behavior ID | 判断と要求する Action |
|---|---|
| `ToyKit.Preset.Follow` | 対象との距離が 4 m 以上なら AdjustDistance で歩き、10 m 以上なら RunToTarget で走ります。6 m 以下で歩行に戻り、2 m 以下で待機します。 |
| `ToyKit.Preset.FollowLeader` | Companion が戦闘対象とは別にリーダーを追います。 |
| `ToyKit.Preset.Chase` | 視認すると RunToTarget で追跡します。停止距離以内か、見失う距離を超えたら待機します。 |
| `ToyKit.Preset.Guard` | 区域内で視認した対象を警戒してから追います。区域を離れると WalkToOffset で持ち場へ戻ります。 |
| `ToyKit.Preset.TimedFlee` | 視認後に Flee で逃げ、時間が来たら FaceTarget で振り返ります。 |
| `ToyKit.Preset.Wander` | 出現地点の周囲に目的地を選び、WalkToOffset と待機を繰り返します。 |
| `ToyKit.Preset.Patrol` | 経路があるときに Patrol を要求します。[PatrolRoute](../../../ToyKit/include/KitCharacter/Behavior/PatrolRoute.h) が各地点の到着と待機を管理します。 |

## 使用例

同じ State に設定する追従速度と停止距離を共有できます。Lua では `ctx:request("ToyKit.RunToTarget", {speed = 8, stopDistance = 2})`、C++ では次のように要求します。

```cpp
#include "KitCharacter/Behavior/CharacterBehavior.h"

struct CatchUp final : toy::kit::runtime::Behavior
{
    void Tick(toy::kit::runtime::BehaviorContext& ctx, float) override
    {
        if (ctx.HasTarget())
            ctx.Request("ToyKit.RunToTarget", nullptr, {.speed = 8.f, .stopDistance = 2.f});
    }
};
```

`MoveTowardPointXZ` は停止距離で移動量を制限します。距離を詰めるだけの場合は RunToTarget、近すぎるときに後退も行う場合は AdjustDistance を使います。

## 戦闘対象を選び直す

`CharacterRuntime::SetTarget` は対象を `TargetHandle` で保持します。対象が破棄されたら C++ の `ctx.Distance()` は空、Lua の `ctx:distance()` は nil を返します。自動索敵では [TargetSelector](../../../ToyKit/include/KitGameplay/TargetSelector.h) が検知結果から活動中の相手を選びます。敵がプレイヤー陣営を探すときは `character::SelectPlayerTeamTarget` が同一コライダーに `C_PLAYER_TEAM` と `C_BODY` の両方を要求します。

## MP と再使用までの待ち時間

[ResourcePool](../../../ToyKit/include/KitGameplay/ResourcePool.h) は最大値から開始します。残量不足や負の消費量では `TryConsume` が false を返し、残量は変わりません。`Restore` は最大値を超えません。

```cpp
toy::kit::ResourcePool mp{100.f};
toy::kit::Cooldown cooldown;

bool TryCast(float cost, float seconds)
{
    if (!cooldown.IsReady() || !mp.TryConsume(cost)) return false;
    cooldown.Start(seconds);
    return true;
}

void UpdateMagic(float dt)
{
    cooldown.Update(dt);
    mp.Restore(4.f * dt);
}
```

[Cooldown](../../../ToyKit/include/KitGameplay/Cooldown.h) の `Progress()` は開始時に 0、使用可能時に 1 です。未使用時や待ち時間ゼロでも 1 を返します。[OniTaiji](../../../Game/OniTaiji/src/Momotaro.cpp) では火球と回復で同じタイマーを使い、死亡中は MP の回復を止めます。
