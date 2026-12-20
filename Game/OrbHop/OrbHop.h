#pragma once

#include "ToyGen/ToyGen.h"

#include <array>

namespace orbhop {

// ジャンプと足場の判定を進め、球の位置とゲームの進行状況を表示する。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "Orb Hop"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float seconds) override;

private:
    void Reset();
    void Refresh();

    toygen::ObjectVisual mPlayer;
    toygen::ObjectVisual mShadow;
    toygen::ObjectVisual mGate;
    std::array<toygen::ObjectVisual, 3> mOrbs;
    std::array<bool, 3> mCollected{};
    std::optional<toygen::OrbitCamera> mCamera;
    std::optional<toygen::HudText> mStatus;
    std::optional<toygen::HudText> mMessage;

    Vector3 mPosition = Vector3::Zero; // Position of the bottom of the sphere.
    Vector3 mMove = Vector3::Zero;
    float mVerticalSpeed = 0.0f;
    float mTime = 0.0f;
    bool mGrounded = true;
    bool mJumpRequested = false;
    bool mWon = false;
};

} // namespace orbhop
