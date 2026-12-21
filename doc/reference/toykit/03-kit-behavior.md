# 第3章 KitBehavior

[ToyKit API リファレンス目次](README.md)

`Agent<TPrefab>` は、Prefab と `IBehavior` を一組として所有します。同じ Prefab の見た目と構成を使いながら、個体ごとに行動を差し替えられます。

`IAgent` は身体の型に依存せずに更新・入力・身体へのアクセスを行う共通インターフェースです。`IAgent` 経由の `GetBody()` は `Prefab&`、`Agent<TPrefab>` 経由では `TPrefab&` を返します。Behavior は省略できます。

| API | 挙動 |
|---|---|
| `Agent<TPrefab>(app, behavior, args...)` | Prefab と Behavior を組み立て、衝突通知を接続して `OnStart()` を呼びます。 |
| `Agent::Update(dt)` / `ProcessInput(input)` | 呼び出し元のシーンなどからフレーム更新や入力を Behavior へ渡します。 |
| `GetBody()` / `GetBehavior()` | 所有する Prefab と Behavior にアクセスします。 |
| `IBehavior::OnStart(body)` / `OnUpdate(body, dt)` / `OnInput(body, input)` / `OnCollision(body, event)` | 独自の行動の初期化・更新・入力・衝突処理を実装します。 |
| `ChaseBehavior::SetTarget(target)` | 追跡先を指定します。視界センサーの検出で追跡を始め、停止距離や見失う距離の条件で待機に戻ります。 |
| `FleeBehavior::SetTarget(target)` | 逃走する相手を指定します。視界センサーの検出で逃走を始めます。 |
| `DirectionTowardPointXZ(body, point)` / `MoveTowardPointXZ(body, point, speed, dt, stopRange)` | XZ 平面で対象への方向を求め、停止距離を考慮して移動します。 |

標準の追跡・逃走は `SetTarget()` で指定した Prefab を `CanSee(*target)` で検知し、その位置から移動先を求めます。対象は `TargetHandle` で参照し、破棄後は `nullptr` として扱います。`MovementUtil` の移動ヘルパーは XZ 座標を操作します。経路探索や障害物回避が必要な場合は行動側で組み合わせます。

[Agent.h](../../../ToyKit/include/KitBehavior/Agent.h) · [IBehavior.h](../../../ToyKit/include/KitBehavior/IBehavior.h) · [ChaseBehavior.h](../../../ToyKit/include/KitBehavior/Presets/ChaseBehavior.h) · [ChaseBehaviorDesc.h](../../../ToyKit/include/KitBehavior/Presets/ChaseBehaviorDesc.h) · [FleeBehavior.h](../../../ToyKit/include/KitBehavior/Presets/FleeBehavior.h) · [FleeBehaviorDesc.h](../../../ToyKit/include/KitBehavior/Presets/FleeBehaviorDesc.h) · [MovementUtil.h](../../../ToyKit/include/KitGameplay/MovementUtil.h)

## Action と状態遷移

`CompositeBehavior` は状態ごとに `IAction` を実行し、遷移条件に従って次の状態を決めます。`ChaseBehavior` と `FleeBehavior` もこの仕組みを使います。[Action 一覧と組み合わせ例](../../examples/onitaiji-npc.md)を参照してください。

## 戦闘対象を選び直す

`CompositeBehavior` と、それを継承する `CombatBehavior` は、固定の `Prefab*` を渡した場合も内部では `TargetHandle` で対象を保持します。対象が破棄されると次のコールバックの `ctx.target` は `nullptr` になります。同じ場所に再生成された個体は別の対象です。

自動索敵を使う場合は、行動側で索敵するタイミングを決めて次の処理を呼びます。

```cpp
void SelectEnemy(const toy::kit::Prefab& body, toy::kit::character::CombatBehavior& ai)
{
    toy::kit::TargetSelector selector;
    selector.maxDistance = 12.0f;
    ai.SetTarget(selector.Select(body, ai.GetTarget()));
}
```

- センサーを有効にし、検知マスクに敵の本体を含めます。既定の `requiredFlags` は同じコライダーに `C_ENEMY_TEAM` と `C_HURTBOX` の両方を要求します。
- 最新の検知結果から、有効なコライダーを持つ活動中かつ未撃破の相手を選びます。現在の相手が候補に残っていれば維持し、外れたら検知距離が最短の相手を返します。候補がなければ空のハンドルです。
- `GetTargetHandle().Resolve()` は個体が存在する間は退場演出中でも参照を返します。返されたポインターを次のフレームに持ち越さず、戦闘可能かどうかは別途判定します。
- `SetTarget` は行動の状態を変更しません。攻撃中に相手を変更したくない場合は、待機中や攻撃終了時に選び直します。

敵側からプレイヤー陣営を探すには `toy::kit::character::SelectPlayerTeamTarget(body, ai.GetTarget())` を使います。センサーは `C_BODY` を検知し、選択時に同じコライダーが `C_PLAYER_TEAM` も持つことを確認します。OniTaiji の Player と Ninja が該当し、攻撃判定や FireBall は対象外です。この関数は候補を返すだけで、AI の追跡先は変更しません。

[TargetSelector.h](../../../ToyKit/include/KitGameplay/TargetSelector.h) · [CompositeBehavior.h](../../../ToyKit/include/KitBehavior/CompositeBehavior.h)

## 使用例

追跡 Behavior を Character に取り付けます。体の設定では必要な視界センサーを有効にし、シーンの `Update()` から Agent を更新します。

```cpp
#include "ToyKit.h"

std::unique_ptr<toy::kit::Agent<toy::kit::Character>> MakeChaser(
    toy::Application& app, const toy::kit::CharacterCreateInfo& body,
    const toy::kit::ChaseBehaviorDesc& settings, toy::kit::Prefab& target)
{
    auto behavior = std::make_unique<toy::kit::ChaseBehavior>(settings);
    behavior->SetTarget(&target);
    return std::make_unique<toy::kit::Agent<toy::kit::Character>>(
        &app, std::move(behavior), body);
}
```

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

[Cooldown](../../../ToyKit/include/KitGameplay/Cooldown.h) の `Progress()` は開始時に 0、使用可能時に 1 です。未使用時や待ち時間ゼロでも 1 を返します。[OniTaiji](../../../Game/OniTaiji/src/Toby.cpp) では火球と回復で同じタイマーを使い、死亡中は MP の回復を止めます。
