#include "Camera/CameraRegistry.h"
#pragma once

#include "KitCharacter/CharacterFactory.h"
#include <vector>

namespace character_designer {

enum class PlayerTestMode { Free, Dummy, Enemy };

class PlayerTest
{
public:
    PlayerTest(toy::Application& app, const toy::kit::character::CharacterData& player,
               PlayerTestMode mode, const toy::kit::character::CharacterData& target);
    ~PlayerTest();
    void ProcessInput(const toy::InputState& input) { mPlayer->ProcessInput(input); }
    void Update(float dt);
    void DrawStatus();
    toy::kit::AgentStates& States() const { return *mPlayer->States(); }
    void ReloadState(const toy::kit::character::BehaviorStateData& state, bool fileChanged);
    toy::kit::Character& Body() const { return mPlayer->GetBody(); }

private:
    toy::CameraManager& mCameras;
    toy::CameraHandle mPrevious;
    std::unique_ptr<toy::kit::Agent<toy::kit::Character>> mPlayer;
    std::vector<std::unique_ptr<toy::kit::Character>> mDummies;
    std::unique_ptr<toy::kit::Agent<toy::kit::Character>> mEnemy;
    std::vector<toy::kit::character::BehaviorStateData> mStates;
    float mPollTime = 0;
    int mHits = 0;
};

} // namespace character_designer
