#pragma once

#include "KitCharacter/Combat/AttackPath.h"

#include "KitCharacter/Actions/MeleeAction.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"
#include "CombatMotion.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

class BossAttack final : public rt::TargetedAttack
{
public:
    BossAttack(rt::AttackSpec attack, bool leap) : TargetedAttack(attack), mLeap(leap) {}

private:
    // 予告は開戦時に生成した一体の羅刹丸だけが付ける。中断時にも解除する。
    void OnTargetChanged(bool active) override
    {
        if (mLeap)
        {
            if (auto* victim = dynamic_cast<toy::kit::Character*>(mTarget.Resolve()))
            {
                victim->SetInt("OniTaiji.LeapTarget", active ? 1 : 0);
            }
        }
    }

    bool mLeap{};
};

inline void RegisterBossActions(rt::CharacterRegistry& registry)
{
    const auto add = [&](std::string id, std::string description, std::string motion)
    {
        rt::ActionSpec spec{id, description, {}};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        spec.catalogOngoing = true;
        registry.RegisterAction(std::move(spec));
        registry.binders.emplace_back([id, motion](auto& bindings, toy::Application* app, auto&, const auto& data)
        {
            const bool enemy = data.id == "Rasetsumaru" && data.role == toy::kit::CharacterRole::Enemy;
            if (!enemy || !data.combat)
            {
                return rt::CharacterRegistry::Resident{};
            }
            auto* assets = app->GetAssetManager();
            const auto index = FindCombatMotion(*assets, data.model, motion);
            if (!index)
            {
                return rt::CharacterRegistry::Resident{};
            }
            const int clip = *index;
            const bool leap = motion == "LeapSmash";
            toy::kit::AttackTiming timing{0.f, 1.f};
            timing.useHitbox = leap;
            if (leap)
            {
                const auto& windows = data.combat->windows;
                const auto first = std::ranges::find(windows, clip, &toy::kit::HitWindow::clip);
                if (first == windows.end())
                {
                    return rt::CharacterRegistry::Resident{};
                }
                timing.hitStart = first->start;
                timing.hitEnd = first->end;
                timing.attackRange = 4.f;
                timing.maxApproach = 3.f;
                timing.returnRatio = 0.f;
            }
            const rt::AttackSpec attack{clip, data.ResolveMotions().idle, timing,
                                        false, toy::AnimFlags::None, true, false};
            auto& action = bindings.actions.at(id);
            action.canStart = [leap](const auto& body, const rt::ActionRequest& request)
            {
                return request.target && request.target->IsActive() && !request.target->IsDefeated() &&
                       request.target->GetBodyCollider() &&
                       (!leap || GetDistanceXZ(body, request.target->GetPosition()) <= 7.f);
            };
            action.create = [attack, leap]
            {
                return std::make_unique<BossAttack>(attack, leap);
            };
            return rt::CharacterRegistry::Resident{};
        });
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
    add("OniTaiji.Roar", "羅刹丸が咆哮する", "Roar");
    add("OniTaiji.LeapSmash", "羅刹丸が跳び込んで金棒を叩きつける", "LeapSmash");
}
} // namespace onitaiji
