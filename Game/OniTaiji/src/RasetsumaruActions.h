#pragma once

#include "KitCharacter/Actions/AttackAction.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"
#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

// 攻撃開始時の対象を固定し、対象が退場した場合は標準の中断処理に戻す。
class RasetsumaruAttack final : public rt::ActionInstance
{
public:
    explicit RasetsumaruAttack(rt::AttackSpec attack) : mAttack(attack) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated() ||
            !mAttack.TryStart(body, request))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || body.IsDefeated())
        {
            return rt::ActionStatus::Cancelled;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun& run) noexcept override
    {
        return mAttack.Finish(body, run);
    }

private:
    rt::AttackAction mAttack;
    toy::kit::TargetHandle mTarget;
};

inline void RegisterRasetsumaruActions(rt::CharacterRegistry& registry)
{
    const auto add = [&](std::string id, std::string description, std::string motion)
    {
        rt::ActionSpec spec{id, description, {}};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        spec.catalogOngoing = true;
        registry.RegisterAction(std::move(spec));
        registry.binders.emplace_back([id, motion](auto& bindings, toy::Application* app, auto&, const auto& data)
        {
            if (data.id != "Rasetsumaru" || data.role != toy::kit::CharacterRole::Enemy || !data.combat)
            {
                return rt::CharacterRegistry::Resident{};
            }
            auto* assets = app->GetAssetManager();
            const auto [mount, path] = assets->SplitPath(data.model);
            const auto mesh = assets->GetMesh(mount, path);
            if (!mesh)
            {
                return rt::CharacterRegistry::Resident{};
            }
            const auto& clips = mesh->GetAnimationClips();
            const auto it = std::ranges::find(clips, motion, &toy::AnimationClip::mName);
            if (it == clips.end())
            {
                return rt::CharacterRegistry::Resident{};
            }
            const int clip = static_cast<int>(it - clips.begin());
            const auto& windows = data.combat->windows;
            const auto first = std::ranges::find(windows, clip, &toy::kit::HitWindow::clip);
            if (first == windows.end())
            {
                return rt::CharacterRegistry::Resident{};
            }
            const rt::AttackSpec attack{clip, data.motions.idle, {first->start, first->end},
                                        false, toy::AnimFlags::None, true, false};
            auto& action = bindings.actions.at(id);
            action.canStart = [](const auto& body, const rt::ActionRequest& request)
            {
                return request.target && request.target->IsActive() && !request.target->IsDefeated() &&
                       request.target->GetBodyCollider() &&
                       GetDistanceXZ(body, request.target->GetPosition()) <= request.State().combat.attackRange;
            };
            action.create = [attack]
            {
                return std::make_unique<RasetsumaruAttack>(attack);
            };
            return rt::CharacterRegistry::Resident{};
        });
    };
    add("OniTaiji.Sweep", "羅刹丸が金棒を横に薙ぐ", "Sweep");
    add("OniTaiji.OverheadSmash", "羅刹丸が金棒を振り下ろす", "OverheadSmash");
}
} // namespace onitaiji
