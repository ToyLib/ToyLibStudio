#include "../Targeting/ActionTarget.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Actions/Combat/MeleeAction.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {
// 演出は開始に成功した一撃だけに紐づけ、完了・中断で購読も破棄する。
class MeleeAction final : public AttackAction
{
    PlayerMeleeOptions options;
    std::shared_ptr<void> hit;

public:
    MeleeAction(AttackSpec attack, PlayerMeleeOptions options)
        : AttackAction(attack), options(std::move(options)) {}

private:
    void OnStarted(Character& body) override
    {
        if (options.onStart)
        {
            options.onStart();
        }
        if (options.onHit)
        {
            hit = body.OnAttackHit().Subscribe([callback = options.onHit](const auto&) { callback(); });
        }
    }
};
} // namespace

ActionSpec MakeMeleeAction(const CharacterDesc& data, PlayerMeleeOptions options)
{
    ActionSpec melee{"Melee", "割り当てた攻撃モーションで近接攻撃する", {}};
    melee.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    AttackSpec attack{};
    if (data.role == CharacterRole::Player)
    {
        const auto clips = data.ResolveMotions();
        attack = {clips.attack, clips.idle, options.timing, data.ResolveLockOn(), options.flags};
        attack.battleIdle = clips.battleIdle;
    }
    else
    {
        // Agent は現在の対象と State の間合いを使い、射程外なら追跡に戻す。
        melee.canStart = [](const Character& body, const ActionRequest& r) {
            return ValidActionTarget(r.target) && GetDistanceXZ(body, r.target->GetPosition()) <= MeleeReachFor(body, *r.target, r.State().combat);
        };
        attack = {data.ResolveMotions().attack, data.ResolveMotions().idle, {0.f, 1.f}, false, AnimFlags::None, true, true};
    }
    melee.create = [attack, options = std::move(options)] {
        return std::make_unique<MeleeAction>(attack, options);
    };
    return melee;
}

namespace {

// 予告中心を開始時に固定し、攻撃モーションの発動通知を一回だけ消費する。
class AreaAttack final : public AttackAction
{
public:
    AreaAttack(AttackSpec attack, AreaAttackDesc area) : AttackAction(attack), mArea(std::move(area))
    {
    }

    std::optional<AreaWarning> Warning() const { return mWarning; }

private:
    bool Begin(Character& body, const ColliderComponent* target) override
    {
        mWarning = AreaWarning{target ? target->GetOwner()->GetPosition() : body.GetPosition(), mArea.radius};
        return AttackAction::Begin(body, target);
    }

    void OnActivate(Character& body) override
    {
        const auto center = mWarning->center;
        mWarning.reset();
        for (const auto& handle : body.AreaTargets(center, mArea.radius, mArea.height, false))
        {
            auto* other = dynamic_cast<Character*>(handle.Resolve());
            if (ValidActionTarget(other))
            {
                body.DealAreaHit(*other, center, mArea.damage);
            }
        }
    }

    AreaAttackDesc mArea;
    std::optional<AreaWarning> mWarning;
};

class LeapAttack final : public TargetedAttack
{
public:
    LeapAttack(AttackSpec attack, std::string id, CharacterRegistry::LeapWarning warning)
        : TargetedAttack(attack), mId(std::move(id)), mWarning(std::move(warning)) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if (!TargetedAttack::TryStart(body, request))
        {
            return false;
        }
        // 壁で短縮される前の予定位置を保持する。対象の移動では更新しない。
        mProgress.origin = body.GetPosition();
        mProgress.destination = mProgress.origin + body.AttackApproachOffset();
        return true;
    }

    LeapProgress Progress() const { return mProgress; }

private:
    void OnTargetChanged(bool active) override
    {
        if (mWarning && mNotified != active)
        {
            mNotified = active;
            mWarning(mId, mTarget, active);
        }
    }

    std::string mId;
    CharacterRegistry::LeapWarning mWarning;
    LeapProgress mProgress;
    bool mNotified{};
};

AttackSpec WindowAttack(const CharacterDesc& data, const WindowMeleeDesc& melee)
{
    const auto clips = character::ResolveMotionClips(data);
    if (!data.combat || !clips.contains(melee.motion))
    {
        throw std::invalid_argument("Missing melee motion: " + melee.id);
    }
    const auto clip = clips.at(melee.motion);
    const auto& windows = data.combat->windows;
    const auto first = std::ranges::find(windows, clip, &HitWindow::clip);
    if (first == windows.end())
    {
        throw std::invalid_argument("Missing melee hit windows: " + melee.id);
    }
    // 攻撃開始時は先頭区間を渡し、各段の判定はキャラクター側の全区間で制御する。
    AttackTiming timing{0.f, 1.f};
    timing.useHitbox = true;
    timing.hitStart = first->start;
    timing.hitEnd = first->end;
    if (const auto& step = melee.approach)
    {
        timing.attackRange = step->stopDistance;
        timing.maxApproach = step->maxDistance;
        timing.returnRatio = step->returnRatio;
    }
    return {clip, data.ResolveMotions().idle, timing, false, AnimFlags::None, true, false};
}

ActionSpec WindowSpec(const WindowMeleeDesc& melee, std::optional<float> range)
{
    const std::string label = range ? "跳び込み攻撃" : "近接攻撃";
    ActionSpec spec{melee.id, melee.description.empty() ? label + " (" + melee.motion + ")" : melee.description, {}};
    spec.preset = range ? "LeapAttack" : "Melee";
    spec.source = ActionSource::Character;
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    spec.canStart = [range](const Character& body, const ActionRequest& request)
    {
        return request.target && request.target->IsActive() && !request.target->IsDefeated() &&
               request.target->GetBodyCollider() &&
               GetDistanceXZ(body, request.target->GetPosition()) <= (range ? *range : request.State().combat.attackRange);
    };
    return spec;
}
} // namespace

std::optional<AreaWarning> InspectArea(const ActionInstance& instance)
{
    if (const auto* area = dynamic_cast<const AreaAttack*>(&instance))
    {
        return area->Warning();
    }
    return {};
}

ActionSpec MakeAreaAttack(const CharacterDesc& data, const AreaAttackDesc& area)
{
    const int clip = character::ResolveMotionClips(data).at(area.motion);
    const AttackSpec attack{clip, data.ResolveMotions().idle, {area.activation, 1.f, 0.f, 0.f, 1.f, false},
                            false, AnimFlags::None, area.atTarget, false, {}, true};
    ActionSpec spec{area.id, area.description.empty() ? "範囲攻撃" : area.description, {}};
    spec.source = ActionSource::Character;
    spec.preset = "AreaAttack";
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    spec.canStart = [required = area.atTarget](const Character&, const ActionRequest& request)
    {
        return !required || (ValidActionTarget(request.target) && request.target->GetBodyCollider());
    };
    spec.create = [attack, area] { return std::make_unique<AreaAttack>(attack, area); };
    return spec;
}

std::optional<LeapProgress> InspectLeap(const ActionInstance& instance)
{
    if (const auto* leap = dynamic_cast<const LeapAttack*>(&instance))
    {
        return leap->Progress();
    }
    return {};
}

ActionSpec MakeLeapAttack(const CharacterDesc& data, const LeapAttackDesc& leap, CharacterRegistry::LeapWarning warning)
{
    const WindowMeleeDesc melee{leap.id, leap.motion, leap.description, leap.approach};
    const auto attack = WindowAttack(data, melee);
    auto spec = WindowSpec(melee, leap.startRange);
    spec.create = [attack, id = leap.id, warning = std::move(warning)]
    {
        return std::make_unique<LeapAttack>(attack, id, warning);
    };
    return spec;
}

ActionSpec MakeWindowMeleeAction(const CharacterDesc& data, const WindowMeleeDesc& melee)
{
    const auto attack = WindowAttack(data, melee);
    auto spec = WindowSpec(melee, {});
    spec.create = [attack]
    {
        return std::make_unique<TargetedAttack>(attack);
    };
    return spec;
}

ActionSpec MakePlayerMeleeAction(const CharacterDesc& data, const SkillDesc& skill, Character& body,
                                 std::map<std::string, Cooldown>& lights,
                                 std::function<void(const SkillSound&)> sound)
{
    PlayerMeleeOptions options;
    options.timing = {skill.start, skill.end, skill.range, skill.approach};
    options.flags = skill.trail ? AnimFlags::Trail : AnimFlags::None;
    options.onStart = [sound, cast = skill.cast] { sound(cast); };
    options.onHit = [&body, &lights, sound, skill] {
        body.StartHitStop(skill.hitStop);
        if (!skill.light.empty() && body.SetLightEnabled(skill.light, true))
        {
            lights[skill.light].Start(skill.flashSeconds);
        }
        sound(skill.hit);
    };
    auto configured = data;
    if (!skill.motion.empty())
    {
        configured.motions.attack = character::ResolveMotionClips(data).at(skill.motion);
    }
    auto spec = MakeMeleeAction(configured, std::move(options));
    spec.preset = "Melee";
    spec.source = ActionSource::Character;
    spec.id = skill.id;
    return spec;
}

} // namespace toy::kit::runtime
