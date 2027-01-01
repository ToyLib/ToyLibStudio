#include "KitGameplay/GameplayEffect.h"
#include "KitCharacter/Combat/Health.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include <algorithm>
#include <array>
#include <limits>

namespace toy::kit::effect {
namespace {
struct Handler
{
    Definition definition;
    Result (*prepare)(const Character&, int, int&);
    double (*apply)(Character&, int);
};

Result PrepareHealHP(const Character& target, int amount, int& total)
{
    const auto status = target.GetStatus();
    if (!status || status->defeated)
    {
        return Result::InvalidTarget;
    }
    // 合算前に残りの回復可能量で制限し、整数のオーバーフローを防ぐ。
    const int remaining = status->maxHp - status->hp - total;
    if (remaining <= 0)
    {
        return Result::NoEffect;
    }
    total += std::min(amount, remaining);
    return Result::Success;
}

double ApplyHealHP(Character& target, int amount)
{
    const auto before = target.GetStatus();
    if (!before)
    {
        return 0;
    }
    health::Heal(target, amount);
    const auto after = target.GetStatus();
    return after ? after->hp - before->hp : 0;
}

Result PrepareHealMP(const Character& target, int amount, int& total)
{
    const auto resource = target.Resource("MP").lock();
    if (!resource || target.IsDefeated())
    {
        return Result::InvalidTarget;
    }
    // 自然回復で生じた端数は ResourcePool に任せ、定義値は整数のまま合算する。
    const auto& pool = resource->pool;
    const int next = total + std::min(amount, std::numeric_limits<int>::max() - total);
    auto restored = pool;
    restored.Restore(static_cast<float>(next));
    if (restored.Value() == pool.Value())
    {
        return Result::NoEffect;
    }
    total = next;
    return Result::Success;
}

double ApplyHealMP(Character& target, int amount)
{
    return target.RestoreResource("MP", static_cast<float>(amount));
}

constexpr Handler kHandlers[] = {
    {{GameplayEffectType::HealHP, "HealHP", "Heal HP", 1, std::numeric_limits<int>::max(), 1},
     PrepareHealHP, ApplyHealHP},
    {{GameplayEffectType::HealMP, "HealMP", "Heal MP", 1, std::numeric_limits<int>::max(), 1},
     PrepareHealMP, ApplyHealMP}
};

const Handler* FindHandler(GameplayEffectType type)
{
    const auto it = std::ranges::find_if(kHandlers, [type](const Handler& handler) {
        return handler.definition.type == type;
    });
    return it == std::end(kHandlers) ? nullptr : it;
}

struct PendingEffect
{
    const Handler* handler{};
    int amount{};
};

// 事前判定と実行で同じ手順を使い、全件の確認が済むまで対象を変更しない。
Result Prepare(const std::vector<GameplayEffectDesc>& effects, const Character& target,
               std::vector<PendingEffect>& pending)
{
    if (!Valid(effects))
    {
        return Result::InvalidEffects;
    }
    for (const auto& effect : effects)
    {
        const auto* handler = FindHandler(effect.type);
        auto it = std::ranges::find(pending, handler, &PendingEffect::handler);
        int amount = it == pending.end() ? 0 : it->amount;
        const auto result = handler->prepare(target, effect.amount, amount);
        if (result == Result::NoEffect)
        {
            continue;
        }
        if (result != Result::Success)
        {
            return result;
        }
        if (it == pending.end())
        {
            pending.push_back({handler, amount});
        }
        else
        {
            it->amount = amount;
        }
    }
    return pending.empty() ? Result::NoEffect : Result::Success;
}
} // namespace

std::span<const Definition> Definitions()
{
    static constexpr auto kDefinitions = [] {
        std::array<Definition, std::size(kHandlers)> definitions{};
        for (std::size_t i = 0; i < definitions.size(); ++i)
        {
            definitions[i] = kHandlers[i].definition;
        }
        return definitions;
    }();
    return kDefinitions;
}

const Definition* FindDefinition(GameplayEffectType type)
{
    const auto definitions = Definitions();
    const auto it = std::ranges::find(definitions, type, &Definition::type);
    return it == definitions.end() ? nullptr : &*it;
}

const Definition* FindDefinition(std::string_view id)
{
    const auto definitions = Definitions();
    const auto it = std::ranges::find(definitions, id, &Definition::id);
    return it == definitions.end() ? nullptr : &*it;
}

bool Valid(const std::vector<GameplayEffectDesc>& effects)
{
    return !effects.empty() && std::ranges::all_of(effects, [](const auto& effect) {
        const auto* definition = FindDefinition(effect.type);
        return definition && effect.amount >= definition->minimum && effect.amount <= definition->maximum;
    });
}

Result CanApply(const std::vector<GameplayEffectDesc>& effects, const Character& target)
{
    std::vector<PendingEffect> pending;
    return Prepare(effects, target, pending);
}

Report Apply(const std::vector<GameplayEffectDesc>& effects, Character& target)
{
    std::vector<PendingEffect> pending;
    Report report{Prepare(effects, target, pending)};
    if (report.result != Result::Success)
    {
        return report;
    }
    for (const auto& entry : pending)
    {
        report.effects.amounts[entry.handler->definition.type] = entry.handler->apply(target, entry.amount);
    }
    return report;
}
} // namespace toy::kit::effect
