#pragma once

#include "Pendulum.h"
#include "ToyGen/ToyGen.h"

#include <array>
#include <vector>

namespace doublependulum {

// 二重振り子の運動を進め、振り子の姿勢と先端の軌跡を描く。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "DOUBLE PENDULUM"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float deltaTime) override;

private:
    void Reset();
    void UpdateScene();
    void RefreshTrails();

    std::array<Pendulum, 2> mPendulums;
    std::array<std::vector<Vector3>, 2> mHistory;
    std::array<std::optional<toygen::Trail>, 2> mTrails;
    struct Rig
    {
        std::array<toygen::ObjectVisual, 2> bobs;
        std::array<toygen::ObjectVisual, 2> rods;
    };
    std::array<Rig, 2> mRigs;
    std::optional<toygen::OrbitCamera> mCamera;
    std::optional<toygen::HudText> mStatus;
    toygen::FixedStepper mStepper{Pendulum::StepSeconds, 48};
    unsigned mSteps = 0;
    bool mPaused = false;
    bool mSlow = false;
    bool mShowTrails = true;
    bool mShowComparison = true;
};

} // namespace doublependulum
