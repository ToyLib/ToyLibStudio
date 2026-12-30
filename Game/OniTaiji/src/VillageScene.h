#pragma once

#include "FieldScene.h"

namespace onitaiji
{

class VillageScene final : public FieldScene
{
public:
    static constexpr auto SceneID{"Village"};

    VillageScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene(SceneID, std::move(items), std::move(progress))
    {
    }

private:
    void BindObjectiveText() override;
};

} // namespace onitaiji
