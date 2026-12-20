#pragma once

#include "LayoutDraft.h"
#include "KitScene/IScene.h"
#include <algorithm>

namespace toy::kit::gear {

// XZ 平面を真上から見る。+X が右、+Z が上。エディタが覆う左右の幅は画面比率で渡す。
struct LayoutOverview
{
    Vector3 center { Vector3::Zero };
    float height { 20.f };
    float zoom { 1.f };
    float altitude { 100.f };
    float depth { 200.f };

    // 押下時の配置からの差分で計算し、点の端をつかんでも中心をカーソルに飛ばさない。
    Vector3 DragPosition(Vector3 start, Vector2 delta, float viewportHeight) const
    {
        const float units = height / zoom / viewportHeight;
        return start + Vector3(delta.x * units, 0, -delta.y * units);
    }

    void Fit(const LayoutDraft& draft, const std::optional<PlayArea>& area, float aspect, float available)
    {
        std::optional<PlayArea> bounds = area;
        auto include = [&](Vector3 p) {
            if (!bounds)
            {
                bounds = PlayArea{p, p};
            }
            auto& [lo, hi] = *bounds;
            lo.x = std::min(lo.x, p.x); hi.x = std::max(hi.x, p.x);
            lo.y = std::min(lo.y, p.y); hi.y = std::max(hi.y, p.y);
            lo.z = std::min(lo.z, p.z); hi.z = std::max(hi.z, p.z);
        };
        for (const auto& g : draft.groups)
        {
            for (const auto& row : g.rows)
            {
                include(row.Position());
            }
        }
        for (const auto& ground : draft.grounds)
        {
            if (ground.contains("position"))
            {
                include(LayoutDraft::Row{ground, {}, nullptr}.Position());
            }
        }
        if (!bounds)
        {
            include(Vector3::Zero);
        }
        center = (bounds->min + bounds->max) * .5f;
        const auto extent = bounds->max - bounds->min;
        height = 1.18f * std::max({12.f, extent.z, extent.x / (aspect * available)});
        altitude = extent.y * .5f + std::max(100.f, height);
        depth = altitude * 2;
        zoom = 1;
    }

    Matrix4 View(float aspect, float shift) const
    {
        const auto target = center + Vector3::UnitX * (shift * aspect * height / zoom * .5f);
        return Matrix4::CreateLookAt(target + Vector3::UnitY * altitude, target, Vector3::UnitZ);
    }
    Matrix4 Projection(float aspect) const
    {
        return Matrix4::CreateOrtho(aspect * height / zoom, height / zoom, .1f, depth);
    }
};

} // namespace toy::kit::gear
