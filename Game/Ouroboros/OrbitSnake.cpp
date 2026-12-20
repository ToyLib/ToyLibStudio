#include "Ouroboros.h"
#include "Ring.h"

#include <algorithm>
#include <cmath>

// Scene 3. Every body orbits the same tilted ring, but a little farther out means a little slower
// (Kepler's third law). Starting from one point, the shear stretches them into a snake and then
// a full ring. The last stretch gathers them back to the same point scene 1 starts from.
namespace ouroboros {
namespace {

constexpr int BodyCount = 72;
constexpr double Seconds = 40.0;
constexpr double SpreadEnd = 22.0;
constexpr double GatherStart = 28.0;
constexpr float RadialBand = 0.10f;  // outermost body is 10% farther out
constexpr float HeadRadius = 0.20f;
const Vector3 HeadColor{1.0f, 0.95f, 0.9f};
constexpr float Turns = 2.0f;        // whole head turns per scene, so the head ends where it began

float Wrap(float angle)
{
    angle = std::fmod(angle + Pi, TwoPi);
    if (angle < 0.0f)
    {
        angle += TwoPi;
    }
    return angle - Pi;
}

// Body 0 is the big white head; the rest shrink toward the tail.
float BodyRadius(int i)
{
    const float u = static_cast<float>(i) / (BodyCount - 1);
    return i == 0 ? HeadRadius : 0.05f + 0.08f * (1.0f - u);
}

Vector3 BodyColor(int i)
{
    return i == 0 ? HeadColor : Tint(1.0f - static_cast<float>(i) / (BodyCount - 1));
}

} // namespace

void Game::InitOrbits()
{
    const auto sphere = toygen::MakeSphere();
    mBodies.reserve(BodyCount);
    for (int i = 0; i < BodyCount; ++i)
    {
        mBodies.push_back(AddVisualObject(Vector3::Zero, BodyRadius(i), sphere,
                                          {.color = BodyColor(i), .lit = false}));
        mBodies.back().SetVisible(false);
    }
    mOrbitsShown = false;
}

void Game::RebuildOrbits(double t, bool active)
{
    if (!active)
    {
        if (mOrbitsShown)
        {
            for (const auto& body : mBodies)
            {
                body.SetVisible(false);
            }
            mOrbitsShown = false;
        }
        return;
    }
    mOrbitsShown = true;

    const float head = Turns * TwoPi * static_cast<float>(t / Seconds);
    const float spread = SmoothStep(static_cast<float>(t / SpreadEnd));
    const float gather = SmoothStep(static_cast<float>((t - GatherStart) / (Seconds - GatherStart)));
    // Lag of the farthest body after SpreadEnd is one full lap minus a gap.
    const float shear = (TwoPi - 0.15f) / (1.0f - std::pow(1.0f + RadialBand, -1.5f)) * spread;

    for (int i = 0; i < BodyCount; ++i)
    {
        const float u = static_cast<float>(i) / (BodyCount - 1);
        const float radiusScale = 1.0f + RadialBand * u;
        const float lag = (1.0f - std::pow(radiusScale, -1.5f)) * shear;
        // Gathering takes the shortest way back to the head, and the band closes with it.
        const float angle = head + Wrap(-lag) * (1.0f - gather);
        const float offset = RadialBand * u * spread * (1.0f - gather);
        const auto& body = mBodies[static_cast<std::size_t>(i)];
        body.SetPosition(CenterAt(angle, 1.0f + offset));
        // At both ends every body looks like the head, so the loop closes on one identical point.
        const float own = spread * (1.0f - gather);
        body.SetScale(std::lerp(HeadRadius, BodyRadius(i), own));
        body.SetColor(Vector3::Lerp(HeadColor, BodyColor(i), own));
        body.SetVisible(true);
    }

    // Pull back while the ring is open, then return to where the other scenes watch from.
    auto view = mCamera->View();
    view.distance = 13.0f + 9.0f * std::sin(Pi * static_cast<float>(t / Seconds));
    mCamera->SetView(view);
}

} // namespace ouroboros
