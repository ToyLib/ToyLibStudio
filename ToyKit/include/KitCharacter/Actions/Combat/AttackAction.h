#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Module/CharacterModule.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/ResourcePool.h"

namespace toy::kit::runtime {

// 複数のスキルでリソース残量とクールダウンを共有する。
struct AbilityResource
{
    ResourcePool pool;
    Cooldown cooldown;

    bool CanUse(float cost, float seconds) const
    {
        auto remaining = pool;
        return cooldown.IsReady() && std::isfinite(seconds) && seconds >= 0 && remaining.TryConsume(cost);
    }

    bool TryUse(float cost, float seconds, auto start)
    {
        if (!CanUse(cost, seconds))
        {
            return false;
        }
        // 自分のリソースを回復する技でも、発動中の増加分を残す。
        const auto before = pool;
        pool.TryConsume(cost);
        if (!start())
        {
            pool = before;
            return false;
        }
        cooldown.Start(seconds);
        return true;
    }
};

struct AttackSpec
{
    int clip, idle;
    AttackTiming timing;
    bool targetRequired{};
    AnimFlags flags{AnimFlags::None};
    bool useContextTarget{};
    bool useStateApproach{};
    std::optional<int> battleIdle{};
    // 発動区間全体を一更新で通過する場合も自然終了時に一度だけ発動する。
    bool activateOnCompletion{};

    int ReturnClip(bool locked) const
    {
        return locked ? battleIdle.value_or(idle) : idle;
    }
};

// 行動可能かと攻撃対象を確認し、攻撃の開始から終了までを一つのアクションとして扱う。
class AttackAction : public ActionInstance
{
public:
    explicit AttackAction(AttackSpec spec) : attack(spec) {}
    bool TryStart(Character& body, const ActionRequest& request) final
    {
        if (!body.IsMovable() || body.IsDefeated())
        {
            return false;
        }
        if (attack.targetRequired && !body.TryLockOnTarget())
        {
            return false;
        }
        const auto* subject = attack.useContextTarget ? ContextTarget(request) : nullptr;
        const auto* target = subject ? subject->GetBodyCollider() : nullptr;
        if (attack.useContextTarget && !target)
        {
            return false;
        }
        if (attack.useStateApproach)
        {
            const auto& style = request.State().combat;
            if (style.ApproachDistance() > 0)
            {
                attack.timing = AttackTiming{.30f, .55f, style.attackRange, style.ApproachDistance()};
            }
        }
        if (!Begin(body, target))
        {
            return false;
        }
        // Actor の通知ではフレームだけを記録し、ランタイムの更新時にエフェクトを生成する。
        activation = body.OnAttackActive().Subscribe([this](const AttackActiveEvent& e) {
            if (e.clipIndex == attack.clip)
            {
                pending = true;
            }
        });
        OnStarted(body);
        return true;
    }
    ActionStatus Update(Character& body, float) final
    {
        const auto* player = body.MotionPlayer();
        const bool finished = attack.activateOnCompletion && activation && !body.IsAttacking() &&
            !body.IsDefeated() && player && (player->IsFinished() ||
                (player->IsLooping() && player->CurrentClip() == attack.ReturnClip(body.IsTargetLocked())));
        if (pending || finished)
        {
            activation.reset();
            pending = false;
            OnActivate(body);
        }
        return body.IsAttacking() ? ActionStatus::Running : ActionStatus::Completed;
    }
    std::string Finish(Character& body, const ActionRun& run) noexcept final
    {
        activation.reset();
        if (run.status != ActionStatus::Completed && body.IsAttacking())
        {
            body.CancelAttack();
            if (!body.IsDefeated())
            {
                body.SetMovable(true);
                body.PlayAnimation(attack.ReturnClip(body.IsTargetLocked()));
            }
        }
        return {};
    }
protected:
    void SetAttack(AttackSpec spec) { attack = spec; }
    virtual const Prefab* ContextTarget(const ActionRequest& request) const { return request.target; }
    virtual bool Begin(Character& body, const ColliderComponent* target)
    {
        return body.PlayAttack(attack.clip, attack.ReturnClip(body.IsTargetLocked()), attack.timing, attack.flags, target);
    }
    virtual void OnStarted(Character&) {}
    virtual void OnActivate(Character&) {}
private:
    AttackSpec attack;
    bool pending{};
    std::shared_ptr<void> activation;
};

// プレイヤーの近接攻撃。クリップは Character の割り当てから解決する。
struct PlayerMeleeOptions
{
    AttackTiming timing{.30f, .55f};
    AnimFlags flags{AnimFlags::None};
    std::function<void()> onStart;
    std::function<void()> onHit;
};

ActionSpec MakeMeleeAction(const CharacterDesc& data, PlayerMeleeOptions options = {});

} // namespace toy::kit::runtime

namespace toy::kit {

// 移動と上半身を占有し、他の技との競合を防ぐ。被弾時は中断する。
template<class Data>
class PlayerAttack : public ResidentAction<Data>, public runtime::AttackAction
{
public:
    PlayerAttack() : runtime::AttackAction({}) {}
    bool PlayerOnly() const final { return true; }
    runtime::ActionSpec Definition() const final
    {
        auto spec = ActionDefinition::Definition();
        spec.policy.channels = {"Movement", "UpperBody"};
        spec.policy.priority = 1;
        spec.policy.interruptible = false;
        spec.policy.cancelOnDamage = true;
        return spec;
    }

    void Bind(Data& data) final
    {
        state = &data;
        SetAttack(Motion());
    }

protected:
    Data& State() const { return *state; }
    virtual runtime::AttackSpec Motion() const = 0;

private:
    Data* state{};
};

// 詠唱を開始できたときだけ共有リソースを消費する。
template<class Data>
class MagicAction : public PlayerAttack<Data>
{
protected:
    virtual runtime::AbilityResource& Resource() const = 0;
    virtual float Cost() const = 0;
    virtual float CooldownSeconds() const = 0;
    virtual bool CanCast(const Character&) const { return true; }

private:
    bool Begin(Character& body, const ColliderComponent* target) final
    {
        if (!CanCast(body))
        {
            return false;
        }
        return Resource().TryUse(Cost(), CooldownSeconds(), [&] {
            return runtime::AttackAction::Begin(body, target);
        });
    }
};

} // namespace toy::kit
