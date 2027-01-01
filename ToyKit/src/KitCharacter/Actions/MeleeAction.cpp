#include "ActionTarget.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Actions/MeleeAction.h"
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

ActionSpec MakeWindowMeleeAction(const CharacterDesc& data, const WindowMeleeDesc& melee)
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
    const AttackSpec attack{clip, data.ResolveMotions().idle, timing, false, AnimFlags::None, true, false};
    ActionSpec spec{melee.id, melee.description.empty() ? "近接攻撃 (" + melee.motion + ")" : melee.description, {}};
    spec.preset = "Melee";
    spec.source = ActionSource::Character;
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    spec.canStart = [](const Character& body, const ActionRequest& request)
    {
        return request.target && request.target->IsActive() && !request.target->IsDefeated() &&
               request.target->GetBodyCollider() &&
               GetDistanceXZ(body, request.target->GetPosition()) <= request.State().combat.attackRange;
    };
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
