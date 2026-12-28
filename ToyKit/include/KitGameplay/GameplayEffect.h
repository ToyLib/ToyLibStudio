#pragma once
#include <map>
#include <span>
#include <string_view>
#include <vector>

namespace toy::kit {
class Character;
enum class GameplayEffectType { HealHP, HealMP };

struct GameplayEffectDesc
{
    GameplayEffectType type{GameplayEffectType::HealHP};
    int amount{1};
    bool operator==(const GameplayEffectDesc&) const = default;
};

namespace effect {
// 保存用の識別子と翻訳用の表示名を分け、入力範囲を実行時の検証と共有する。
struct Definition
{
    GameplayEffectType type{};
    std::string_view id;
    const char* label{};
    int minimum{};
    int maximum{};
    int defaultAmount{};

    GameplayEffectDesc Create() const { return {type, defaultAmount}; }
};

std::span<const Definition> Definitions();
const Definition* FindDefinition(GameplayEffectType type);
const Definition* FindDefinition(std::string_view id);

enum class Result { Success, InvalidTarget, NoEffect, InvalidEffects };
// 同じ種類の効果は実際に適用した量を合計する。未適用の種類は 0 を返す。
struct AppliedEffects
{
    std::map<GameplayEffectType, double> amounts;

    double Amount(GameplayEffectType type) const
    {
        const auto it = amounts.find(type);
        return it == amounts.end() ? 0 : it->second;
    }
};

struct Report
{
    Result result{};
    AppliedEffects effects{};
};

bool Valid(const std::vector<GameplayEffectDesc>& effects);
Result CanApply(const std::vector<GameplayEffectDesc>& effects, const Character& target);
Report Apply(const std::vector<GameplayEffectDesc>& effects, Character& target);
}
} // namespace toy::kit
