#pragma once

#include "Utils/MathUtil.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace toy::kit::gear::monitor {

// 画面中心をずらした投影にも対応する。描画距離全体ではなく、注視点付近までを図示する。
struct CameraDiagram
{
    Vector3 eye, forward, heading;
    std::array<Vector3, 8> corners;
    float depth, horizontalFov, verticalFov, aspect;
    bool perspective;

    static std::optional<CameraDiagram> Make(const Matrix4& world, const Matrix4& projection,
                                             float distance, bool buildCorners = true)
    {
        const auto& p = projection.mat;
        if (std::abs(p[0][0]) < 1e-6f || std::abs(p[1][1]) < 1e-6f)
        {
            return {};
        }
        CameraDiagram d{};
        d.eye = world.GetTranslation();
        d.forward = world.GetZAxis();
        d.heading = Vector3(d.forward.x, 0, d.forward.z);
        if (d.heading.IsZero())
        {
            d.heading = Vector3::UnitZ;
        }
        d.heading.Normalize();
        d.depth = distance > .001f ? distance * 1.25f : 10.f;
        d.perspective = p[2][3] != 0;
        d.aspect = std::abs(p[1][1] / p[0][0]);

        // ToyLib の行ベクトル規約で NDC の -1 / +1 を視点座標へ戻す。
        const auto offset = [&](int axis, float edge, float z) {
            const float w = z * p[2][3] + p[3][3];
            return (edge * w - z * p[2][axis] - p[3][axis]) / p[axis][axis];
        };
        if (d.perspective)
        {
            const auto angle = [&](int axis) {
                return Math::ToDegrees(std::abs(std::atan(offset(axis, 1, 1)) -
                                                std::atan(offset(axis, -1, 1))));
            };
            d.horizontalFov = angle(0);
            d.verticalFov = angle(1);
        }
        if (!buildCorners)
        {
            return d;
        }
        for (int i = 0; i < 8; ++i)
        {
            const float z = i < 4 ? 0.f : d.depth;
            d.corners[i] = d.eye + d.forward * z +
                world.GetXAxis() * offset(0, i & 1 ? 1.f : -1.f, z) +
                world.GetYAxis() * offset(1, i & 2 ? 1.f : -1.f, z);
            const auto& v = d.corners[i];
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
            {
                return {};
            }
        }
        return d;
    }

    Vector2 Project(Vector3 point, bool side) const
    {
        return side ? Vector2(Vector3::Dot(point - eye, heading), point.y)
                    : Vector2(point.x, point.z);
    }
};
} // namespace toy::kit::gear::monitor
