#pragma once

#include "KitCharacter/Character.h"
#include <algorithm>

namespace toy::kit::health {

inline std::optional<toy::kit::CharacterStatus> ReadStatus(const toy::IntParameters& values)
{
    const int maximum = values.GetInt("maxHp").value_or(0);
    if (maximum <= 0)
    {
        return std::nullopt;
    }
    const int hp = std::clamp(values.GetInt("hp").value_or(maximum), 0, maximum);
    return toy::kit::CharacterStatus{hp, maximum, hp == 0, values.GetInt("despawnOnDeath").value_or(1) == 1};
}

// 標準の被ダメージ計算にだけ適用する。設定時に現在 HP を変えず、0 で解除する。
inline void SetMinimumHP(Character& body, int minimum)
{
    body.SetInt("minimumHp", std::max(0, minimum));
}

inline void InitializeStatus(toy::kit::Character& body)
{
    if (const auto status = body.GetStatus())
    {
        body.SetInt("hp", status->maxHp);
    }
    body.SetHitReceiver([](toy::kit::Character& target, const toy::IntParameters& hit) {
        const auto status = target.GetStatus();
        const int damage = hit.GetInt("damage").value_or(0);
        if (status && damage > 0)
        {
            const int defense = std::max(0, target.GetInt("defense").value_or(0));
            const int applied = std::max(1, damage - defense);
            const int floor = std::clamp(target.GetInt("minimumHp").value_or(0), 0, status->hp);
            if (status->hp > floor)
            {
                target.SetInt("hp", std::max(floor, status->hp - applied));
            }
        }
    });
}

inline void Heal(toy::kit::Character& body, int amount)
{
    const auto status = body.GetStatus();
    if (status && !status->defeated && amount > 0)
    {
        body.SetInt("hp", status->hp + std::min(amount, status->maxHp - status->hp));
    }
}

} // namespace toy::kit::health
