#pragma once
#include "Environment/EnvironmentState.h"
#include <array>

namespace toy::detail
{
// 時刻に依存する評価結果を固定せず、割り込み時点の天候の比率を保持する。
class WeatherTransition
{
public:
    void Begin(EnvironmentSettings& settings, const EnvironmentState& current,
               WeatherType type, float intensity, float durationSec);
    float RemainingSeconds() const { return mDuration - mElapsed; }
    EnvironmentState Advance(const EnvironmentSettings& settings, const GameTime& time, float dt);

private:
    using Weights = std::array<float, static_cast<std::size_t>(WeatherType::SNOW) + 1>;
    Weights CurrentWeights(WeatherType target) const;
    float Progress() const;

    Weights mFrom{};
    EnvironmentState::Overlay mOverlay{};
    float mDuration{};
    float mElapsed{};
};
}
