#pragma once

#include "FieldScene.h"
#include "KitCutscene/ShotSequence.h"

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
    void UpdateMorningPeach(float dt);
    Vector3 PlacePeach(toy::Actor& peach, float time, float t, bool morning);
    toy::kit::DirectionDesc mDirection;
    toy::kit::cutscene::Cutscene mDrift;
    toy::kit::cutscene::Cutscene mCradle;
    float mFruitScale{};
    void PlayMemory(const std::string& scenario);
    void ShowMemory(bool past);
    void ReleasePeach(float dt);
    float mAfterMemoryTime{};
    float mReleaseTime{};
    int mBowClip{};
    Vector3 mReleaseStart{};
    Vector3 mDownstream{};
    Vector3 mRiverEye{};
    std::uint64_t mMemoryView{};
    float mCurrentOffset{};
    Vector3 mUpstream{};
    Vector3 mShallows{};
    float mPeachTime{};
    std::uint64_t mPeachView{};
    bool mReturning{};
};

} // namespace onitaiji
