#pragma once

#include "FieldScene.h"
#include <deque>

namespace onitaiji {

class MountainScene final : public FieldScene
{
public:
    MountainScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene("Mountain", std::move(items), std::move(progress))
    {
    }

    void Update(float dt) override;

private:
    void TrackTrail(float dt);
    std::deque<Vector3> mTrail{};
    float mSeparated{};
    void RegroupAtSummit();
    void UpdateBeacons();
    std::set<std::string> mLit;
};

} // namespace onitaiji
