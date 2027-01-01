#pragma once

#include "FieldScene.h"
#include "KitScenario/Cutscene/Cutscene.h"
#include "KitScenario/Direction/DirectionDocument.h"
#include "KitGameplay/Cooldown.h"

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

    void ProcessInput(const toy::InputState& input) override;
    bool AllowsPause() const override;

private:
    void DefineWorld() override;
    void UnloadScene() override;
    PeachSlots PhasePeaches() const override;
    void UpdateLanding(float dt);
    void GatherParty();
    bool NearPier() const;
    void UpdateDeparture(float dt);
    toy::kit::DirectionDesc mDirection;
    toy::kit::cutscene::Cutscene mSailing;
    bool mBoarded{};
    void OnLayoutLoaded() override;
    void OnCharactersPlaced() override;
    void BindObjectiveText() override;
    Vector3 mBoatOrigin{};
    Vector3 mSurfOrigin{};
    float mTide{};
    toy::kit::cutscene::Cutscene mLanding;
    toy::kit::Cooldown mSpawnDelay;
    int mRunClip{};
    std::uint64_t mCoastView{};
};

} // namespace onitaiji
