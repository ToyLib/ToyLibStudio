#pragma once

#include "FieldScene.h"

namespace onitaiji
{

class CoastScene final : public FieldScene
{
public:
    static constexpr auto SceneID{"Coast"};

    CoastScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene(SceneID, std::move(items), std::move(progress))
    {
    }

    void Update(float dt) override;

private:
    void OnLayoutLoaded() override;
    void OnCharactersPlaced() override;
    void BindObjectiveText() override;
    Vector3 mBoatOrigin{};
    Vector3 mSurfOrigin{};
    float mTide{};
    bool mReachedPier{};
};

} // namespace onitaiji
