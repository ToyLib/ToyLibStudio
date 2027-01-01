#pragma once
#include "CastAction.h"
#include "KitGameplay/MovementUtil.h"
#include "KitGameplay/Projectile/ProjectileGroup.h"
#include "KitGameplay/Projectile/ProjectileShot.h"
#include "Physics/ColliderComponent.h"

namespace toy::kit {

// 詠唱開始時の対象を記録し、発射までにロックが変わった場合は正面に撃つ。
template<class Context>
class FireProjectileAction final : public CastAction<Context>
{
public:
    std::string Description() const override { return "飛翔体を発射"; }

private:
    uint64_t targetId{};

    void OnStarted(Character& body) override
    {
        const auto* target = body.GetLockedTarget();
        targetId = Prefab::TargetId(target);
        if (target)
        {
            FaceTowardPointXZ(body, target->GetCenterPosition());
        }
        CastAction<Context>::OnStarted(body);
    }

    void OnActivate(Character& body) override
    {
        const auto& [player, skill, clip] = this->State();
        const auto origin = player.Center(skill.height) + body.GetForward() * skill.forward;
        const auto* target = body.GetLockedTarget();
        if (!targetId || Prefab::TargetId(target) != targetId)
        {
            target = nullptr;
        }
        auto direction = target ? target->GetCenterPosition() - origin : body.GetForward();
        if (direction.LengthSq() < Math::NearZeroEpsilon)
        {
            direction = body.GetForward();
        }
        direction.Normalize();
        Shoot(origin, direction, target);
    }

    // 生成した弾と弾幕は PlayerSkills に渡し、発射アクション終了後も更新する。
    void Shoot(Vector3 origin, Vector3 direction, const ColliderComponent* target)
    {
        using Shot = typename Context::ShotType;
        auto& [player, skill, clip] = this->State();
        const auto& [flight, particles] = player.assets.at(skill.projectile);
        IntParameters overrides;
        if (skill.damage)
        {
            overrides.SetInt("damage", *skill.damage);
        }
        const auto info = Shot::MakeCreateInfo(particles, flight.desc, player.body, overrides);
        auto spawn = [&](Vector3 position) -> Shot& {
            std::function<void()> onHit;
            if constexpr (!std::is_same_v<Shot, ProjectileShot>)
            {
                onHit = [&player, sound = skill.hit] { player.Sound(sound); };
            }
            auto& shot = player.shots.Spawn(std::move(onHit), player.app, position, direction, target,
                                            player.body, flight, info);
            if constexpr (std::is_same_v<Shot, ProjectileShot>)
            {
                if (!skill.hit.path.empty())
                {
                    shot.OverrideSound(skill.hit.path, skill.hit.volume);
                }
            }
            return shot;
        };
        if (!flight.desc.orbit)
        {
            spawn(origin);
            return;
        }
        auto pattern = MakeGroupBehavior(flight);
        auto group = std::make_unique<ProjectileGroup>(pattern);
        for (int i = 0; i < pattern.Count(); ++i)
        {
            group->Attach(i, spawn(player.Center(skill.height) + pattern.Slot(i).offset).Body());
        }
        player.groups.push_back({std::move(group), skill.height});
    }
};

} // namespace toy::kit
