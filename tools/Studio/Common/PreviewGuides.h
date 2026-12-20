#pragma once

#include "Asset/Geometry/Polygon.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace studio {
struct PreviewGuides
{
    Matrix4 view;
    Matrix4 projection;
    ImVec2 size;
    ImDrawList* draw;

    void Line(Vector3 a, Vector3 b, ImU32 color) const
    {
        // 視野の端がカメラの後ろまで伸びても、手前の部分は残す。
        a = Vector3::TransformWithPerspDiv(a, view, 1);
        b = Vector3::TransformWithPerspDiv(b, view, 1);
        const float nearZ = -projection.mat[3][2] / projection.mat[2][2];
        if (a.z < nearZ && b.z < nearZ)
        {
            return;
        }
        if (a.z < nearZ)
        {
            a += (b - a) * ((nearZ - a.z) / (b.z - a.z));
        }
        if (b.z < nearZ)
        {
            b += (a - b) * ((nearZ - b.z) / (a.z - b.z));
        }
        auto screen = [&](Vector3 point)
        {
            const auto p = Vector3::TransformWithPerspDiv(point, projection, 1);
            return ImVec2((1 + p.x) * size.x * .5f, (1 - p.y) * size.y * .5f);
        };
        draw->AddLine(screen(a), screen(b), color, 1.8f);
    }

    void Grid(float range) const
    {
        const int extent = int(std::ceil(range));
        for (int i = -extent; i <= extent; ++i)
        {
            const auto color = IM_COL32(186, 210, 227, i % 5 ? 32 : 75);
            Line(Vector3(i, 0, -extent), Vector3(i, 0, extent), color);
            Line(Vector3(-extent, 0, i), Vector3(extent, 0, i), color);
        }
    }

    void Axes() const
    {
        Line(Vector3::Zero, Vector3::UnitX, IM_COL32(255, 87, 77, 255));
        Line(Vector3::Zero, Vector3::UnitY, IM_COL32(100, 240, 119, 255));
        Line(Vector3::Zero, Vector3::UnitZ, IM_COL32(73, 147, 255, 255));
    }

    void Box(const toy::Cube& box, ImU32 color) const
    {
        auto corner = [&](int i)
        {
            return Vector3(i & 1 ? box.max.x : box.min.x, i & 2 ? box.max.y : box.min.y,
                           i & 4 ? box.max.z : box.min.z);
        };
        for (int i = 0; i < 8; ++i)
        {
            for (int axis : {1, 2, 4})
            {
                if (!(i & axis))
                {
                    Line(corner(i), corner(i | axis), color);
                }
            }
        }
    }

};
} // namespace studio
