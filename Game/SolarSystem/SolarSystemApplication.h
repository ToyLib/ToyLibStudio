#pragma once

#include "SolarSystemSimulation.h"
#include "ToyGen/ToyGen.h"

#include <array>

namespace solarsystem {

// 天体の公転位置をシミュレーション時刻から求め、観測用カメラとともに更新する。
class SolarSystemApplication final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "SOLAR SYSTEM"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float deltaTime) override;

private:
    void Reset();
    void UpdateScene();
    void AimCamera();
    void RefreshHUD();
    void SelectPlanetAt(const Vector2& point);

    std::array<toy::Actor*, Planets.size()> mBodies{};
    std::array<std::optional<toygen::Label>, Planets.size()> mLabels{};
    toy::Actor* mSun = nullptr;
    toy::Actor* mRings = nullptr;
    std::optional<toygen::Lines> mOrbits;
    std::optional<toygen::OrbitCamera> mCamera;
    std::optional<toygen::HudText> mStatus;
    std::optional<toygen::HudText> mDetails;

    toygen::Clock mClock;
    std::size_t mSelected = 2;
    bool mFollow = false;
    bool mShowOrbits = true;
    bool mShowLabels = true;
};

} // namespace solarsystem
