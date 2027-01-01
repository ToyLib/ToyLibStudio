#pragma once

#include "KitGameplay/Projectile/ProjectileAsset.h"
#include "KitGameplay/Projectile/Projectile.h"
#include "KitGameplay/Projectile/ProjectileGroup.h"
#include <map>

namespace toy::kit {

// 攻撃判定のない飛翔体を一括再生する。ゲーム内の演出と Designer で同じ更新順を使う。
class ProjectileEffect
{
public:
    using ScriptFactory = std::function<ProjectileBehavior(const std::string&, bool group)>;

    ProjectileEffect(Application& app, const ProjectileAsset& asset, const ParticleEffectDesc& particle, const Vector3& center,
                     const Vector3& direction = Vector3::UnitZ, const ColliderComponent* target = nullptr,
                     const ScriptFactory& preview = {})
    {
        const auto& desc = asset.desc;
        const auto info = MakeProjectileCreateInfo(desc, particle);
        std::optional<GroupBehavior> pattern;
        if (desc.orbit)
        {
            if (preview)
            {
                pattern.emplace(*desc.orbit, desc.motion.speed, preview(asset.groupSource, true));
            }
            else
            {
                pattern.emplace(MakeGroupBehavior(asset));
            }
            mGroup = std::make_unique<ProjectileGroup>(*pattern);
        }
        const int count = pattern ? pattern->Count() : 1;
        mShots.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            auto& shot = mShots.emplace_back(std::make_unique<Projectile>(&app, info));
            shot->SetPosition(pattern ? center + pattern->Slot(i).offset : center);
            shot->StartMotion(direction, desc.motion, target,
                              preview ? preview(asset.individualSource, false) : MakeProjectileBehavior(asset));
            if (pattern)
            {
                mGroup->Attach(i, *shot);
            }
            shot->SetVisible(true);
        }
    }

    void Update(float dt, const Vector3& center, const ColliderComponent* target = nullptr)
    {
        if (mGroup)
        {
            mGroup->Update(dt, center);
        }
        for (auto& shot : mShots)
        {
            shot->UpdateMotion(dt, target);
        }
    }

    bool IsExpired() const { return mShots.front()->IsExpired(); }
    bool IsGrouped() const { return mGroup && !mGroup->Empty(); }
    std::size_t Count() const { return mShots.size(); }
    const Projectile& Shot(std::size_t index) const { return *mShots.at(index); }

private:
    std::vector<std::unique_ptr<Projectile>> mShots;
    std::unique_ptr<ProjectileGroup> mGroup;
};
// 対象の寿命を延ばさず、同じ対象・演出への要求を次の更新までまとめる。
class TargetEffects
{
public:
    void Request(const std::string& id, TargetHandle target)
    {
        if (!id.empty() && target.Resolve())
        {
            mEntries[{target.InstanceId(), id}] = {target, nullptr};
        }
    }

    void Update(float deltaTime, auto&& create)
    {
        for (auto& [key, entry] : mEntries)
        {
            auto* target = entry.target.Resolve();
            if (!target || !target->IsActive() || target->IsDefeated())
            {
                entry.visual.reset();
                continue;
            }
            const auto center = target->GetPosition();
            if (!entry.visual)
            {
                entry.visual = create(key.second, center);
            }
            if (entry.visual)
            {
                entry.visual->Update(deltaTime, center);
            }
        }
        std::erase_if(mEntries, [](const auto& item)
        {
            const auto& visual = item.second.visual;
            return !visual || visual->IsExpired();
        });
    }

    bool Empty() const { return mEntries.empty(); }
    void Clear() { mEntries.clear(); }

private:
    struct Entry
    {
        TargetHandle target;
        std::unique_ptr<ProjectileEffect> visual;
    };
    std::map<std::pair<uint64_t, std::string>, Entry> mEntries;
};

} // namespace toy::kit
