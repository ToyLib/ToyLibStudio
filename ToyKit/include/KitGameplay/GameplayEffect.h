#pragma once
#include <vector>

namespace toy::kit {
class Character;
enum class GameplayEffectType { HealHP };

struct GameplayEffectDesc
{
    GameplayEffectType type = GameplayEffectType::HealHP;
    int amount = 1;
    bool operator==(const GameplayEffectDesc&) const = default;
};

namespace effect {
enum class Result { Success, InvalidTarget, NoEffect, InvalidEffects };
struct Report { Result result; int healed = 0; };

bool Valid(const std::vector<GameplayEffectDesc>& effects);
Result CanApply(const std::vector<GameplayEffectDesc>& effects, const Character& target);
Report Apply(const std::vector<GameplayEffectDesc>& effects, Character& target);
}
} // namespace toy::kit
