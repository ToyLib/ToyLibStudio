#pragma once

#include "Camera/CameraRegistry.h"

#include "PreviewPlayback.h"
#include <vector>

namespace character_designer {

enum class PlayerTestMode { Free, Dummy, Enemy };

class PlayerTest : public PreviewPlayback
{
public:
    PlayerTest(toy::Application& app, const toy::kit::character::CharacterData& player,
               PlayerTestMode mode, const toy::kit::character::CharacterData& target,
               const toy::kit::character::PlayerBehaviorFactory& factory = {});
    ~PlayerTest();
    void ProcessInput(const toy::InputState& input);
    void Update(float dt);
    void DrawStatus();
    toy::kit::AgentStates& States() const { return *mPlayer->States(); }
    toy::kit::Character& Body() const { return mPlayer->GetBody(); }

private:
    toy::CameraManager& mCameras;
    toy::CameraHandle mPrevious;
    std::unique_ptr<toy::kit::Agent<toy::kit::Character>> mPlayer;
    std::vector<std::unique_ptr<toy::kit::Character>> mDummies;
    std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> mEnemy;
    bool mStepInput = false;
    int mHits = 0;
};

} // namespace character_designer
