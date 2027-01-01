#pragma once

#include "FieldScene.h"
#include "KitScenario/Cutscene/ShotSequence.h"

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
    void ProcessInput(const toy::InputState& input) override;

private:
    void DefineWorld() override;
    void BindObjectiveText() override;
    void OnCharactersPlaced() override;
    void UnloadScene() override;
    void UpdatePeach(float dt);
    void UpdateCradle(float dt);
    Vector3 PlacePeach(toy::Actor& peach, float time, float t, bool morning);
    const std::string& MemoryPeachId() const { return mDirection.cuts.at("Release").shots.back().tracking.value().subject; }
    const std::string& YoungMasterId() const { return mDirection.cuts.at("Release").shots.front().tracking.value().subject; }
    toy::kit::DirectionDesc mDirection;
    toy::kit::cutscene::Cutscene mDrift;
    toy::kit::cutscene::Cutscene mCradle;
    float mFruitScale{};
    void PlayMemory(const std::string& scenario);
    void ShowMemory(bool past);
    void ReleasePeach(float dt);
    toy::kit::cutscene::Cutscene mAfterMemory;
    toy::kit::cutscene::Cutscene mRelease;
    int mBowClip{};
    std::uint64_t mMemoryView{};
    float mCurrentOffset{};
    Vector3 mUpstream{};
    Vector3 mShallows{};
    float mPeachTime{};
    std::uint64_t mPeachView{};
};

} // namespace onitaiji
