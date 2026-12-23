#include "KitProjectile/FireProjectileAction.h"
#include "Asset/AssetManager.h"
#include "Toby.h"
#include "CharacterStatus.h"
#include "TobyBehavior.h"
#include "KitCharacter/StateMachinePresets.h"
#include "FireBall.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitCore/Audio.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

namespace onitaiji {
namespace {

// TobyState はプレイヤー 1 体につき一つ。技ごとに作り直す Action より長く生きる。
// Field から Battle に移っても MP、魔法の待ち時間、発射済みの火球を引き継ぐ。
struct TobyState
{
    toy::Application* app;
    toy::kit::Character& body;
    toy::kit::PlayerMotions motions;
    toy::kit::runtime::AbilityResource magic{toy::kit::ResourcePool(100), {}};
    std::vector<std::unique_ptr<FireBall>> shots;
    std::vector<std::unique_ptr<toy::kit::ProjectileGroup>> groups;
    toy::kit::ProjectileAsset flight;
    toy::kit::ProjectileAsset healAsset;
    std::unique_ptr<toy::kit::ProjectileEffect> heal;
    toy::kit::Cooldown swordFlash;

    void FlashSword()
    {
        if (body.SetLightEnabled("SwordHit", true))
            swordFlash.Start(.12f);
    }

    // プレイヤー個体にだけ共有状態を作る。登録時や一覧出力時には呼ばれない。
    static std::shared_ptr<TobyState> Create(toy::Application* app, toy::kit::Character& body,
                                             const toy::kit::CharacterDesc& data)
    {
        if (data.role != toy::kit::CharacterRole::Player)
        {
            return {};
        }
        return std::make_shared<TobyState>(app, body, data.ResolvePlayerMotions());
    }

    // 通常時の再生速度を設定し、この個体が倒れたときの後処理を接続する。
    TobyState(toy::Application* app, toy::kit::Character& body, const toy::kit::PlayerMotions& motions)
        : app(app), body(body), motions(motions)
    {
        flight = toy::kit::LoadProjectile(app->GetAssetManager()->ResolvePath(toy::Mount::KitGear, "Projectiles/OrbitVolley.json"));
        healAsset = toy::kit::LoadProjectile(app->GetAssetManager()->ResolvePath(toy::Mount::KitGear, "Projectiles/Heal.json"));
        body.SetAnimationSpeed(1.5f);
        body.OnDamaged().Connect([&body, death = motions.death](const auto&) {
            // 致死ダメージの瞬間に攻撃判定とロックを解除し、死亡モーションを通常速度で流す。
            // シーンの遷移先は FieldSceneBase が送る Dead シグナルで決まる。
            if (!body.IsDefeated())
            {
                return;
            }
            body.SetAnimationSpeed(1.f);
            body.SetAttackColliderActive(false);
            body.ReleaseTarget();
            body.PlayAnimationOnce(death, -1);
        });
    }

    // 共通の待ち時間と演出を進め、生存中は MP を毎秒 4 回復する。
    void Update(float dt)
    {
        magic.cooldown.Update(dt);
        if (!body.IsDefeated())
        {
            magic.pool.Restore(4.f * dt);
            if (!body.IsHitStopping())
            {
                body.SetAnimationSpeed(1.5f);
            }
        }
        // 発動済みの演出は、プレイヤーが倒れた後もそれぞれの寿命まで更新する。
        UpdateEffects(dt);
    }

    // 回復の光と発射済みの火球を更新し、寿命を迎えたものを回収する。
    void UpdateEffects(float dt)
    {
        // 斬撃が中断されても消灯し、連続命中時は最後の命中から数える。
        if (swordFlash.IsActive())
        {
            swordFlash.Update(dt);
            if (swordFlash.IsReady()) body.SetLightEnabled("SwordHit", false);
        }
        if (heal)
        {
            heal->Update(dt, body.GetPosition());
            if (heal->IsExpired())
            {
                heal.reset();
            }
        }

        // FireBall::Update が true を返すのは相手の被弾判定への命中を検出した一度だけ。
        for (auto& group : groups) group->Update(dt, body.GetPosition() + Vector3(0, 1.6f, 0));
        std::erase_if(groups, [](const auto& group) { return group->Empty(); });
        for (auto& shot : shots)
        {
            if (!shot->Update(dt, body.GetLockedTarget()))
            {
                continue;
            }
            toy::kit::PlaySE(app, toy::Mount::ToyKit, "SE/Hit.wav", {.volume = 1.f});
        }
        std::erase_if(shots, [](const auto& shot) { return shot->IsFinished(); });
    }
};

// 攻撃の実行と終了判定は ToyKit.Melee に任せ、剣の設定と演出だけを個体に結び付ける。
void BindSword(toy::kit::runtime::CharacterRegistry& registry, const toy::kit::CharacterDesc& data,
               std::shared_ptr<TobyState> state)
{
    if (data.id != "Toby" || !data.combat) return;

    toy::kit::runtime::PlayerMeleeOptions sword;
    sword.timing = {.30f, .55f, 3.f, 2.5f};
    sword.flags = toy::AnimFlags::Trail;
    sword.onStart = [state] {
        toy::kit::PlaySE(state->app, toy::Mount::KitGear, "SE/Shake.wav", {.volume = .5f});
    };
    sword.onHit = [state] {
        state->body.StartHitStop(.08f);
        state->FlashSword();
        toy::kit::PlaySE(state->app, toy::Mount::KitGear, "SE/Attack.wav", {.volume = 1.f});
    };
    registry.actions.at("ToyKit.Melee") = toy::kit::runtime::MakeMeleeAction(data, std::move(sword));
}

// 回復と火球は詠唱モーションの発動通知で効果を出す。最後の false で近接判定を無効にする。
// MagicAction は詠唱の開始に成功したときだけ MP を消費し、共通のクールダウンを開始する。
constexpr toy::kit::AttackTiming castTiming{.35f, .55f, 0.f, 0.f, 1.f, false};

// 二つの魔法が同じ MP と再使用の待ち時間を使う。
class TobyMagic : public toy::kit::MagicAction<TobyState>
{
    toy::kit::runtime::AbilityResource& Resource() const final { return State().magic; }
};

// 詠唱が発動点まで進んだときに Toby 自身を回復する。
class HealAction final : public TobyMagic
{
public:
    std::string Id() const override { return "OniTaiji.Toby.Heal"; }
    std::string Description() const override { return "回復"; }
    float Cost() const override { return 25.f; }
    float CooldownSeconds() const override { return 4.f; }
    toy::kit::runtime::AttackSpec Motion() const override
    {
        return {14, State().motions.idle, castTiming};
    }

    // 詠唱開始を音で知らせる。HP の変更は発動通知まで待つ。
    void OnStarted(toy::kit::Character&) override
    {
        toy::kit::PlaySE(State().app, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .5f});
    }
    // HP を 30 回復し、現在位置から回復の演出を始める。
    void OnActivate(toy::kit::Character& body) override
    {
        onitaiji::Heal(body, 30);
        State().heal = std::make_unique<toy::kit::ProjectileEffect>(*State().app, State().healAsset, body.GetPosition());
    }
};

// 詠唱開始時の相手を記録し、発動時のロック状態に応じて火球を放つ。
class FireAction final : public toy::kit::FireProjectileAction<TobyState>
{
    toy::kit::runtime::AbilityResource& Resource() const override { return State().magic; }
    float Cost() const override { return 10.f; }
    float CooldownSeconds() const override { return 2.f; }
    toy::kit::runtime::AttackSpec Motion() const override
    {
        return {15, State().motions.idle, castTiming, true, toy::AnimFlags::Trail};
    }

    void Cast() override
    {
        toy::kit::PlaySE(State().app, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = .5f});
    }

    Vector3 Origin(toy::kit::Character& body) const override
    {
        return body.GetPosition() + body.GetForward() * .4f + Vector3(0, 1.6f, 0);
    }

    void Launch(toy::kit::Character& body, Vector3 origin, Vector3 direction, const toy::ColliderComponent* target) override
    {
        auto& state = State();
        const auto& flight = state.flight;
        const auto info = FireBall::MakeCreateInfo(*state.app, flight.desc, body, {{"damage", 6}});
        auto spawn = [&](Vector3 position) -> FireBall& {
            return *state.shots.emplace_back(std::make_unique<FireBall>(
                state.app, position, direction, target, body, flight, info));
        };
        if (!flight.desc.orbit)
        {
            spawn(origin);
            return;
        }
        auto pattern = toy::kit::MakeGroupBehavior(flight);
        const auto center = body.GetPosition() + Vector3(0, 1.6f, 0);
        auto group = std::make_unique<toy::kit::ProjectileGroup>(pattern);
        for (int i = 0; i < pattern.Count(); ++i)
            group->Attach(i, spawn(center + pattern.Slot(i).offset).Body());
        state.groups.push_back(std::move(group));
    }
};

} // namespace

// 二つの魔法と標準の近接攻撃で個体ごとの TobyState を共有する。
void Toby::RegisterActions()
{
    toy::kit::runtime::ResidentActions<TobyState>::OnBind(Registry(), BindSword);
    Action<FireAction>();
    Action<HealAction>();
}

// 所有権は個体に残し、再生成時には古い HUD 参照が失効するようにする。
std::weak_ptr<const toy::kit::runtime::AbilityResource> Toby::Magic(
    const toy::kit::runtime::CharacterRuntime& player)
{
    auto state = player.ResidentState<TobyState>();
    if (!state)
    {
        return {};
    }
    return std::shared_ptr<const toy::kit::runtime::AbilityResource>(state, &state->magic);
}

// 探索と戦闘は同じ技を使うが、それぞれ独立して Lua 版を選べる。
void Toby::RegisterBehaviors()
{
    Behavior<TobyField>();
    Behavior<TobyBattle>();
}

// 既存のグラフと同じ条件 ID で、Kit 標準の攻撃終了待ちを使う。
void Toby::RegisterConditions()
{
    Condition("OniTaiji.Toby.TargetLocked", toy::kit::PlayerStateMachine::TargetLocked);
    Condition("OniTaiji.Toby.TargetReleased", toy::kit::PlayerStateMachine::TargetReleased);
}

// 会話・復帰・死亡は Player の標準構成。探索と戦闘の入力だけを Toby 用に差し替える。
class TobyStateMachine final : public toy::kit::PlayerStateMachine
{
public:
    TobyStateMachine() : PlayerStateMachine("OniTaiji.Toby.TargetLocked", "OniTaiji.Toby.TargetReleased") {}

private:
    void Configure() override
    {
        State("Field").Behavior<TobyField>();
        State("Battle").Behavior<TobyBattle>();
    }
};

// 本編と Designer で共有する原本を登録する。
void Toby::RegisterStates()
{
    StateMachine<TobyStateMachine>("Toby").AssignTo("Toby");
}

} // namespace onitaiji
