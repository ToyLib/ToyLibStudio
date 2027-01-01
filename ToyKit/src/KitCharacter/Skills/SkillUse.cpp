#include "KitCharacter/Skills/SkillUse.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include <utility>
#include "KitCharacter/Actions/Combat/HealAction.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::skill_use {
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id, const Character& target)
{
    const auto& skills = player.Skills();
    const auto skill = std::ranges::find(skills, id, &SkillDesc::id);
    if (skill == skills.end())
    {
        return SkillUseResult::NotLearned;
    }
    if (!skill->usableFromMenu)
    {
        return SkillUseResult::NotUsableFromMenu;
    }
    if (!player.GetBody().IsActive() || player.GetBody().IsDefeated() || !target.IsActive())
    {
        return SkillUseResult::InvalidTarget;
    }
    if (!player.Actions().Active().empty() || player.GetBody().IsAttacking())
    {
        return SkillUseResult::Busy;
    }
    switch (effect::CanApply(skill->effects, target))
    {
    case effect::Result::InvalidTarget: return SkillUseResult::InvalidTarget;
    case effect::Result::InvalidEffects: return SkillUseResult::NotUsableFromMenu;
    case effect::Result::NoEffect: return SkillUseResult::NoEffect;
    case effect::Result::Success: break;
    }
    if (skill->resource.empty() && skill->cost == 0 && skill->cooldown == 0)
    {
        return SkillUseResult::Success;
    }
    const auto resource = player.Resource(skill->resource).lock();
    if (!resource)
    {
        return SkillUseResult::InsufficientResource;
    }
    if (!resource->cooldown.IsReady())
    {
        return SkillUseResult::CoolingDown;
    }
    if (!resource->CanUse(skill->cost, skill->cooldown))
    {
        return SkillUseResult::InsufficientResource;
    }
    return SkillUseResult::Success;
}

SkillUseReport UseFromMenu(runtime::CharacterRuntime& player, const std::string& id, Character& target)
{
    const auto result = CanUseFromMenu(player, id, target);
    if (result != SkillUseResult::Success)
    {
        return {result};
    }
    const auto& skill = *std::ranges::find(player.Skills(), id, &SkillDesc::id);
    SkillUseReport report{SkillUseResult::NoEffect};
    auto apply = [&] {
        auto applied = effect::Apply(skill.effects, target);
        if (applied.result != effect::Result::Success)
        {
            return false;
        }
        report = {SkillUseResult::Success, std::move(applied.effects)};
        return true;
    };
    if (skill.resource.empty())
    {
        apply();
    }
    else if (auto resource = player.SkillResource(skill.resource).lock())
    {
        resource->TryUse(skill.cost, skill.cooldown, apply);
    }
    if (report.result == SkillUseResult::Success && skill.type == SkillType::Heal)
    {
        player.RequestEffect(skill.projectile, target.GetTargetHandle());
    }
    return report;
}
} // namespace toy::kit::skill_use

namespace toy::kit::runtime {

// 開始時に対象を固定し、発動時に回復可能な相手だけを再検査する。
class CombatHeal final : public AttackAction
{
public:
    CombatHeal(AttackSpec attack, CombatHealDesc heal) : AttackAction(attack), mHeal(std::move(heal))
    {
    }

private:
    using Target = CombatHealDesc::Target;
    CombatHealDesc mHeal;
    TargetHandle mTarget{};
    std::weak_ptr<AbilityResource> mPool;

    std::vector<TargetHandle> Candidates(Character& body) const
    {
        if (mHeal.target == Target::Area)
        {
            return body.AreaTargets(body.GetPosition(), mHeal.range, mHeal.height, true);
        }
        if (mHeal.target == Target::Self)
        {
            return {body.GetTargetHandle()};
        }
        auto* ally = dynamic_cast<Character*>(mTarget.Resolve());
        if (!ally || ally == &body || !body.IsPlayerTeamBody() || !ally->IsPlayerTeamBody() ||
            GetDistanceXZ(body, ally->GetPosition()) > mHeal.range ||
            std::abs(body.GetPosition().y - ally->GetPosition().y) > mHeal.height)
        {
            return {};
        }
        return {mTarget};
    }

    bool Apply(Character& body, bool preview) const
    {
        bool applied{};
        for (const auto& handle : Candidates(body))
        {
            auto* ally = dynamic_cast<Character*>(handle.Resolve());
            if (!ally || !ally->IsActive() || ally->IsDefeated() ||
                effect::CanApply(mHeal.effects, *ally) != effect::Result::Success)
            {
                continue;
            }
            if (preview)
            {
                return true;
            }
            if (effect::Apply(mHeal.effects, *ally).result == effect::Result::Success)
            {
                applied = true;
            }
        }
        return applied;
    }

    const Prefab* ContextTarget(const ActionRequest& request) const override
    {
        // 仲間の戦闘対象は敵のため、味方を指定していない時はリーダーを回復する。
        const auto* selected = dynamic_cast<const Character*>(request.target);
        return selected && selected->IsPlayerTeamBody() ? request.target : request.leader;
    }

    bool Begin(Character& body, const ColliderComponent* target) override
    {
        if (target)
        {
            auto* ally = dynamic_cast<Character*>(Character::FromActor(target->GetOwner()));
            if (!ally)
            {
                return false;
            }
            mTarget = ally->GetTargetHandle();
        }
        if (!mHeal.resource.empty())
        {
            const auto it = body.mResources.find(mHeal.resource);
            auto pool = it == body.mResources.end() ? nullptr : it->second.lock();
            if (!pool || !pool->CanUse(mHeal.cost, mHeal.cooldown))
            {
                return false;
            }
            mPool = pool;
        }
        return Apply(body, true) && AttackAction::Begin(body, target);
    }

    void OnActivate(Character& body) override
    {
        if (mHeal.resource.empty())
        {
            Apply(body, false);
        }
        else if (auto pool = mPool.lock())
        {
            // 全員が満タンになった場合は消費せず、MP 回復を含む場合も一度だけ精算する。
            if (Apply(body, true))
            {
                pool->TryUse(mHeal.cost, mHeal.cooldown, [&] { return Apply(body, false); });
            }
        }
    }
};

ActionSpec MakeCombatHeal(const CharacterDesc& data, const CombatHealDesc& heal)
{
    const int clip = character::ResolveMotionClips(data).at(heal.motion);
    const AttackSpec attack{clip, data.ResolveMotions().idle, {heal.activation, 1.f, 0.f, 0.f, 1.f, false},
                            false, AnimFlags::None, heal.target == CombatHealDesc::Target::Ally, false, {}, true};
    ActionSpec spec{heal.id, heal.description.empty() ? "戦闘中の回復" : heal.description, {}};
    spec.source = ActionSource::Character;
    spec.preset = "Heal";
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    spec.create = [attack, heal] { return std::make_unique<CombatHeal>(attack, heal); };
    return spec;
}
} // namespace toy::kit::runtime
