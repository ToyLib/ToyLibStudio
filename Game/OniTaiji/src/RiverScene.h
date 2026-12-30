#pragma once

#include "FieldScene.h"

namespace onitaiji
{

class RiverScene final : public FieldScene
{
public:
    static constexpr auto SceneID{"River"};

    RiverScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene(SceneID, std::move(items), std::move(progress))
    {
    }

    void Update(float dt) override;

private:
    void DefineWorld() override;
    void BindObjectiveText() override;
    float mCurrentOffset{};
};

} // namespace onitaiji
