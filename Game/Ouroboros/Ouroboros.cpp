#include "Ouroboros.h"
#include "Ring.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace ouroboros {
namespace {


constexpr double LoopSeconds = 40.0;   // scene 1 length
constexpr double OrbitSeconds = 40.0;  // scene 3 length
constexpr double TotalSeconds = LoopSeconds + GridSnake::Seconds + OrbitSeconds;
constexpr double GrowEnd = 16.0;    // the head runs ahead until the ring closes
constexpr double HoldEnd = 26.0;    // the closed ring keeps turning
constexpr int Samples = 288;
constexpr float Turns = 3.0f;       // whole turns per loop, so the head returns to its start

// Arc length behind the head, in radians. Full ring is just under 2 pi so the head overlaps the tail.
float TrailLength(double t)
{
    constexpr float full = TwoPi - 0.02f;
    if (t < GrowEnd)
    {
        return full * SmoothStep(static_cast<float>(t / GrowEnd));
    }
    if (t < HoldEnd)
    {
        return full;
    }
    return full * (1.0f - SmoothStep(static_cast<float>((t - HoldEnd) / (LoopSeconds - HoldEnd))));
}

// The tail keeps the head's heading while it is eaten, so the head angle is uniform.
float HeadAngle(double t) { return Turns * TwoPi * static_cast<float>(t / LoopSeconds); }

} // namespace

void Game::InitGame()
{
    SetSceneStyle({.background = Vector3{0.004f, 0.004f, 0.012f}, .bloom = 0.55f});

    for (auto& trail : mTrails)
    {
        trail = AddTrail(SnakeGradient(), 0.18f, 1.0f, Samples + 1);
    }
    mHead = AddVisualObject(Vector3::Zero, 0.2f, toygen::MakeSphere(),
        {.color = Vector3{1.0f, 0.95f, 0.9f}, .lit = false});

    mCamera = AddOrbitCamera({.yaw = mYaw, .pitch = 0.55f, .distance = 13.0f,
                              .minDistance = 6.0f, .maxDistance = 30.0f});
    mCamera->Aim(Vector3::Zero);
    AddHudText(Vector2{24.0f, 22.0f}, "OUROBOROS", Vector3{0.80f, 0.78f, 0.90f}, 22);
    AddHudText(Vector2{24.0f, 50.0f}, "Drag orbit  |  Wheel zoom  |  Space pause  |  R restart  |  1 / 2 / 3 scene",
               Vector3{0.40f, 0.42f, 0.55f}, 14);
    InitOrbits();
    mGridSnake.Init(*this);
    mGridSnake.Hide();
    Rebuild(0.0, true);
}

void Game::ProcessInput(const toy::InputState& input)
{
    if (Pressed(input, toy::Key::Space))
    {
        mClock.TogglePause();
    }
    if (Pressed(input, toy::Key::R) || Pressed(input, toy::Key::Num1))
    {
        mClock.Reset();
    }
    if (Pressed(input, toy::Key::Num2))
    {
        mClock.Reset();
        mClock.Advance(LoopSeconds);
    }
    if (Pressed(input, toy::Key::Num3))
    {
        mClock.Reset();
        mClock.Advance(LoopSeconds + GridSnake::Seconds);
    }
    mCamera->Navigate(input);
    mCamera->Aim(Vector3::Zero);
}

void Game::UpdateGame(float deltaTime)
{
    mClock.Advance(std::clamp(deltaTime, 0.0f, 0.1f));
    const double t = std::fmod(mClock.Time(), TotalSeconds);
    if (!mClock.IsPaused())
    {
        auto view = mCamera->View();
        view.yaw += 0.06f * deltaTime;
        mCamera->SetView(view);
    }
    const double gridStart = LoopSeconds;
    const double orbitStart = LoopSeconds + GridSnake::Seconds;
    if (t < gridStart)
    {
        mGridSnake.Hide();
        RebuildOrbits(0.0, false);
        Rebuild(t, true);
    }
    else if (t < orbitStart)
    {
        RebuildOrbits(0.0, false);
        Rebuild(0.0, false);
        mGridSnake.Update(t - gridStart);
    }
    else
    {
        mGridSnake.Hide();
        Rebuild(0.0, false);
        RebuildOrbits(t - orbitStart, true);
    }
}

void Game::Rebuild(double t, bool active)
{
    const float length = TrailLength(t);
    const float headAngle = HeadAngle(t);
    const bool visible = active && length > 0.03f;

    std::vector<Vector3> points(Samples + 1);
    for (int strand = 0; strand < Strands; ++strand)
    {
        const float phase = TwoPi * strand / Strands;
        for (int i = 0; i <= Samples; ++i)
        {
            const float s = static_cast<float>(i) / Samples;  // 0 tail .. 1 head
            const float angle = headAngle - length * (1.0f - s);
            // A tube that swells toward the head and twists along the body.
            const float radius = (0.03f + 0.20f * s * s) * SmoothStep(length * 2.0f);
            const float twist = phase + 6.0f * angle;
            const Vector3 radial{std::cos(angle), 0.0f, std::sin(angle)};
            points[i] = CenterAt(angle) + radius * (std::cos(twist) * radial + std::sin(twist) * Vector3::UnitY);
        }
        mTrails[strand]->SetVisible(visible);
        if (visible)
        {
            mTrails[strand]->SetPoints(points);
        }
    }
    mHead.SetVisible(visible);
    mHead.SetPosition(CenterAt(headAngle));
}

} // namespace ouroboros
