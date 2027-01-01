#pragma once
#include "KitCharacter/Actions/Combat/AttackAction.h"

namespace toy::kit {

// 発動コストと再使用時間は同じリソースを使う技で共有する。
template<class Context>
class CastAction : public MagicAction<Context>
{
public:
    std::string Id() const final { return this->State().skill.id; }

private:
    runtime::AbilityResource& Resource() const final
    {
        const auto& [player, skill, clip] = this->State();
        return player.pools.at(skill.resource).resource;
    }

    float Cost() const final { return this->State().skill.cost; }
    float CooldownSeconds() const final { return this->State().skill.cooldown; }

    runtime::AttackSpec Motion() const final
    {
        const auto& [player, skill, clip] = this->State();
        runtime::AttackSpec attack{clip, player.mMotions.idle, {skill.start, skill.end, 0, 0, 1, false},
                                   skill.requireTarget, skill.trail ? AnimFlags::Trail : AnimFlags::None};
        attack.battleIdle = player.mMotions.battleIdle;
        return attack;
    }

protected:
    void OnStarted(Character&) override
    {
        const auto& [player, skill, clip] = this->State();
        player.Sound(skill.cast);
    }
};

} // namespace toy::kit
