#pragma once

#include "KitCharacter/Combat/AttackPath.h"

#include "KitCharacter/Character.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

inline void RegisterBossActions(rt::CharacterRegistry& registry)
{
    // 同じ仲間を狙う予告が重なった場合は、最後の解除まで HUD 表示を続ける。
    registry.onLeapWarning = [](const std::string& id, toy::kit::TargetHandle target, bool active)
    {
        if (id != "OniTaiji.LeapSmash")
        {
            return;
        }
        if (auto* victim = dynamic_cast<toy::kit::Character*>(target.Resolve()))
        {
            const int count = victim->GetInt("OniTaiji.LeapTarget").value_or(0);
            victim->SetInt("OniTaiji.LeapTarget", active ? count + 1 : std::max(0, count - 1));
        }
    };

    registry.binders.emplace_back([](auto& bindings, toy::Application* app, auto&, const auto& data)
    {
        if (data.id == "SarukichiCompanion" && data.role == toy::kit::CharacterRole::Companion && data.combat)
        {
            // 回り込む側に壁があるときは Lua 側で反転させる。
            bindings.actions.at("ToyKit.Strafe").canStart = [app](const auto& body, const rt::ActionRequest& r)
            {
                if (!r.target)
                {
                    return false;
                }
                const auto forward = DirectionTowardPointXZ(body, r.target->GetPosition());
                const auto origin = body.GetPosition() + Vector3(0, 1, 0);
                const auto side = Vector3(forward.z, 0, -forward.x) * r.offset.x;
                return toy::kit::ClearAttackPath(*app, body, origin, origin + side);
            };
        }
        return rt::CharacterRegistry::Resident{};
    });
}
} // namespace onitaiji
