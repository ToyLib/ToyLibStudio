#pragma once
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include <map>

namespace toy::kit::runtime {

// 攻撃開始時の対象を固定し、対象が退場した場合は標準の中断処理に戻す。
class TargetedAttack : public ActionInstance
{
public:
    explicit TargetedAttack(AttackSpec attack) : mAttack(attack) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated() ||
            !mAttack.TryStart(body, request))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        OnTargetChanged(true);
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || body.IsDefeated())
        {
            return ActionStatus::Cancelled;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(Character& body, const ActionRun& run) noexcept override
    {
        OnTargetChanged(false);
        return mAttack.Finish(body, run);
    }

private:
    virtual void OnTargetChanged(bool) {}

    AttackAction mAttack;

protected:
    TargetHandle mTarget;
};

struct AreaWarning
{
    Vector3 center{};
    float radius{};
};

std::optional<AreaWarning> InspectArea(const ActionInstance& instance);
ActionSpec MakeAreaAttack(const CharacterDesc& data, const AreaAttackDesc& area);

struct LeapProgress
{
    Vector3 origin{}, destination{};
};

std::optional<LeapProgress> InspectLeap(const ActionInstance& instance);
ActionSpec MakeLeapAttack(const CharacterDesc& data, const LeapAttackDesc& leap, CharacterRegistry::LeapWarning warning);
ActionSpec MakeWindowMeleeAction(const CharacterDesc& data, const WindowMeleeDesc& melee);

// 発光の残り時間は攻撃終了後も PlayerSkills が管理する。
ActionSpec MakePlayerMeleeAction(const CharacterDesc& data, const SkillDesc& skill, Character& body,
                                 std::map<std::string, Cooldown>& lights,
                                 std::function<void(const SkillSound&)> sound);

} // namespace toy::kit::runtime
