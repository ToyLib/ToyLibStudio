#include "KitGameplay/GameplayEffect.h"
#include "KitCharacter/Combat/Health.h"
#include <algorithm>

namespace toy::kit::effect {
bool Valid(const std::vector<GameplayEffectDesc>& effects)
{
    return !effects.empty() && std::ranges::all_of(effects, [](const auto& effect) {
        return effect.type == GameplayEffectType::HealHP && effect.amount > 0;
    });
}

Result CanApply(const std::vector<GameplayEffectDesc>& effects, const Character& target)
{
    if (!Valid(effects))
    {
        return Result::InvalidEffects;
    }
    const auto status = target.GetStatus();
    if (!status || status->defeated)
    {
        return Result::InvalidTarget;
    }
    return status->hp < status->maxHp ? Result::Success : Result::NoEffect;
}

Report Apply(const std::vector<GameplayEffectDesc>& effects, Character& target)
{
    const auto result = CanApply(effects, target);
    if (result != Result::Success)
    {
        return {result};
    }
    const auto before = *target.GetStatus();
    int amount = 0;
    for (const auto& effect : effects)
    {
        amount += std::min(effect.amount, before.maxHp - before.hp - amount);
    }
    health::Heal(target, amount);
    return {result, target.GetStatus()->hp - before.hp};
}
} // namespace toy::kit::effect
