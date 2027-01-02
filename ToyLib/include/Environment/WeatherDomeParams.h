#pragma once
#include "Utils/MathUtil.h"

namespace toy
{
// 空の勾配に掛ける色と、仰角に依存しない加算分を分けて補間する。
struct WeatherDomeParams
{
    Vector3 gradient{};
    Vector3 cloud{};
    float skyOffset{};
    float thresholdLow{.38f};
    float thresholdHigh{.70f};
    float coverage{};
    float opacity{1.f};
    float lightning{};
    float hazeHeight{};
    float celestial{};
    float simpleStars{};
};
}
