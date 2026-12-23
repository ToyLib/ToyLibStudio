# 第3章 KitBehavior

[ToyKit API リファレンス目次](README.md)

`IBehavior` は `Prefab&` を通して身体を動かす行動です。身体と組み合わせるには、`IAgent` を型付きにした `TypedAgent<TPrefab>` を実装します（[使用例](#使用例)）。

`IAgent` は身体の型に依存せずに更新・入力・身体へのアクセスを行う共通インターフェースです。`IAgent` 経由の `GetBody()` は `Prefab&`、`TypedAgent<TPrefab>` 経由では `TPrefab&` を返します。

| API | 挙動 |
|---|---|
| `IAgent::Update(dt)` / `ProcessInput(input)` | 呼び出し元のシーンなどからフレーム更新や入力を渡します。 |
| `GetBody()` / `GetBehavior()` | Agent が持つ Prefab と Behavior にアクセスします。 |
| `IBehavior::OnStart(body)` / `OnUpdate(body, dt)` / `OnInput(body, input)` | 独自の行動の初期化・更新・入力処理を実装します。 |
| `ChaseBehavior::SetTarget(target)` | 追跡先を指定します。視界センサーの検出で追跡を始め、停止距離や見失う距離の条件で待機に戻ります。 |
| `FleeBehavior::SetTarget(target)` | 逃走する相手を指定します。視界センサーの検出で逃走を始めます。 |
| `DirectionTowardPointXZ(body, point)` / `MoveTowardPointXZ(body, point, speed, dt, stopRange)` | XZ 平面で対象への方向を求め、停止距離を考慮して移動します。 |

標準の追跡・逃走は `SetTarget()` で指定した Prefab を `CanSee(*target)` で検知し、その位置から移動先を求めます。対象は `TargetHandle` で参照し、破棄後は `nullptr` として扱います。`MovementUtil` の移動ヘルパーは XZ 座標を操作します。経路探索や障害物回避が必要な場合は行動側で組み合わせます。

[Agent.h](../../../ToyKit/include/KitBehavior/Agent.h) · [IBehavior.h](../../../ToyKit/include/KitBehavior/IBehavior.h) · [ChaseBehavior.h](../../../ToyKit/include/KitBehavior/Presets/ChaseBehavior.h) · [ChaseBehaviorDesc.h](../../../ToyKit/include/KitBehavior/Presets/ChaseBehaviorDesc.h) · [FleeBehavior.h](../../../ToyKit/include/KitBehavior/Presets/FleeBehavior.h) · [FleeBehaviorDesc.h](../../../ToyKit/include/KitBehavior/Presets/FleeBehaviorDesc.h) · [MovementUtil.h](../../../ToyKit/include/KitGameplay/MovementUtil.h)

## 徘徊・追従・警備のプリセット

`ToyKit.h` または各ヘッダーを読み込みます。`BehaviorAgent` は[使用例](#使用例)で定義するクラスです。各クラスは引数なしで生成でき、同名の `Desc` を渡すと距離・時間・速度・アニメーションを変更できます。距離は XZ 平面で測り、遷移条件が成立した次の更新で状態を切り替えます。

| プリセット | 既定の動作 |
|---|---|
| [WanderBehavior](../../../ToyKit/include/KitBehavior/Presets/WanderBehavior.h) | 1〜3秒待機し、初期位置から半径5の円周上に選んだ地点へ2〜4秒かけて歩きます。目的地と所要時間は歩き始めるたびに抽選します。 |
| [FollowBehavior](../../../ToyKit/include/KitBehavior/Presets/FollowBehavior.h) | 視界センサーを使わず、距離4以上で歩き、10以上で走ります。6以下で歩行に戻り、2以下または対象の消失で待機します。 |
| [GuardBehavior](../../../ToyKit/include/KitBehavior/Presets/GuardBehavior.h) | 持ち場から半径15以内の相手を視認すると1秒間警戒し、距離2まで追跡して再び警戒します。攻撃は行いません。 |

```cpp
using namespace toy::kit;
WanderBehaviorDesc roam;
roam.radius = 8.0f;
auto villager = std::make_unique<BehaviorAgent>(app, bodyDesc, std::make_unique<WanderBehavior>(roam), village);

auto follow = std::make_unique<FollowBehavior>();
follow->SetTarget(&player);
auto companion = std::make_unique<BehaviorAgent>(app, bodyDesc, std::move(follow), start);

auto guard = std::make_unique<GuardBehavior>();
guard->SetTarget(&player);
auto gatekeeper = std::make_unique<BehaviorAgent>(app, guardBodyDesc, std::move(guard), gate);
```

- 追従距離の設定では、`startDistance` と `resumeDistance` をそれぞれ `stopDistance` より大きく、`catchUpDistance` より小さくします。停止距離が負の場合や順序が不正な場合は `std::invalid_argument` が発生します。
- 警備には本体の視界センサーが必要です。警戒中は視認を確認し、追跡中は距離で判定します。対象が消える、本体との距離が `loseDistance`（既定20）を超える、または本体か対象が警備範囲を出ると追跡を終了し、帰還が済むまで再追跡しません。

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

追跡 Behavior を Character に取り付ける Agent の例です。体の設定では必要な視界センサーを有効にし、シーンの `Update()` から Agent を更新します。`OnStart()` は配置位置を基準にする行動があるので、位置を決めてから呼びます。

```cpp
#include "ToyKit.h"
#include <memory>

class BehaviorAgent final : public toy::kit::TypedAgent<toy::kit::Character>
{
public:
    BehaviorAgent(toy::Application* app, const toy::kit::CharacterCreateInfo& desc,
                  std::unique_ptr<toy::kit::IBehavior> behavior, const Vector3& position)
        : mBody(app, desc), mBehavior(std::move(behavior))
    {
        mBody.SetPosition(position);
        mBehavior->OnStart(mBody);
    }
    void Update(float dt) override
    {
        if (mBody.IsActive()) mBehavior->OnUpdate(mBody, dt);
    }
    void ProcessInput(const toy::InputState& input) override
    {
        if (mBody.IsActive()) mBehavior->OnInput(mBody, input);
    }
    toy::kit::Character& GetBody() override { return mBody; }
    const toy::kit::Character& GetBody() const override { return mBody; }
    toy::kit::IBehavior* GetBehavior() override { return mBehavior.get(); }
    const toy::kit::IBehavior* GetBehavior() const override { return mBehavior.get(); }

private:
    toy::kit::Character mBody;
    std::unique_ptr<toy::kit::IBehavior> mBehavior;
};

std::unique_ptr<BehaviorAgent> MakeChaser(
    toy::Application& app, const toy::kit::CharacterCreateInfo& body,
    const toy::kit::ChaseBehaviorDesc& settings, toy::kit::Prefab& target)
{
    auto behavior = std::make_unique<toy::kit::ChaseBehavior>(settings);
    behavior->SetTarget(&target);
    return std::make_unique<BehaviorAgent>(&app, body, std::move(behavior), Vector3::Zero);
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
