#pragma once

#include "KitGameplay/Projectile/ProjectileShot.h"
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace toy::kit {

// 発射アクションが終わっても射手側で保持する。弾群の位置更新後に一度だけ進める。
template<class Shot = ProjectileShot>
class ProjectileShots
{
public:
    template<class... Args>
    Shot& Spawn(std::function<void()> onHit, Args&&... args)
    {
        auto shot = std::make_unique<Shot>(std::forward<Args>(args)...);
        mEntries.push_back({std::move(shot), std::move(onHit)});
        return *mEntries.back().shot;
    }

    void Update(float dt, const ColliderComponent* target)
    {
        for (auto& entry : mEntries)
        {
            if (entry.shot->Update(dt, target) && entry.onHit)
            {
                entry.onHit();
            }
        }
        std::erase_if(mEntries, [](const auto& entry) { return entry.shot->IsFinished(); });
    }

    void Deactivate()
    {
        for (auto& entry : mEntries)
        {
            entry.shot->Body().SetCollisionEnabled(false);
            entry.shot->Body().SetVisible(false);
        }
    }

    bool Empty() const { return mEntries.empty(); }

private:
    struct Entry
    {
        std::unique_ptr<Shot> shot;
        std::function<void()> onHit;
    };
    std::vector<Entry> mEntries;
};

} // namespace toy::kit
