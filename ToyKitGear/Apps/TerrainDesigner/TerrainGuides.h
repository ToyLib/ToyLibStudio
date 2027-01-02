#pragma once

#include "Environment/TerrainData.h"
#include "GearEditor/PreviewGuides.h"
#include "../../src/GearEditor/Layout/TerrainEditor.h"
#include <imgui.h>

namespace terrain_designer
{
struct TerrainGuides
{
    bool wire{}, sea{}, slope{};
    float seaLevel{}, angle{35};

    static void DrawBrush(const studio::PreviewGuides& world, const toy::TerrainData& grid,
                          const toy::kit::gear::TerrainEditor::BrushPreview& cursor)
    {
        const float cells = float(grid.resolution-1);
        const auto [x,z,r,color] = cursor;
        auto surface = [&](float px, float pz) {
            const float y = grid.SampleGrid((.5f+px/grid.width)*cells,(.5f-pz/grid.depth)*cells);
            return Vector3(px,y,pz);
        };
        const float w = grid.width*.5f, d = grid.depth*.5f;
        auto inside = [&](Vector3 p) {
            return std::abs(p.x) <= w && std::abs(p.z) <= d;
        };

        // 大きなブラシでは輪郭の分割数を増やし、地形の起伏に追従させる。
        const int segments = std::clamp(int(8*r*cells/std::min(grid.width,grid.depth)),64,1024);
        auto previous = surface(x+r,z);
        for (int i = 1; i <= segments; ++i)
        {
            const float theta = Math::ToRadians(360.f*i/segments);
            const auto point = surface(x+r*std::cos(theta),z+r*std::sin(theta));
            if (inside(previous) && inside(point))
            {
                world.Line(previous,point,color);
            }
            previous = point;
        }
        const auto center = surface(x,z);
        if (inside(center))
        {
            for (float arm : {-r*.18f,r*.18f})
            {
                world.Line(center,surface(std::clamp(x+arm,-w,w),z),color);
                world.Line(center,surface(x,std::clamp(z+arm,-d,d)),color);
            }
        }
    }

    void Draw(const studio::PreviewGuides& world, const toy::TerrainData& grid) const
    {
        if (grid.heights.empty())
        {
            return;
        }
        const auto n = grid.resolution;
        const unsigned step = std::max(1u,(n-1)/32);
        if (wire || slope)
        {
            for (unsigned z = 0; z+step < n; z += step)
            {
                for (unsigned x = 0; x+step < n; x += step)
                {
                    const auto i = z*n+x;
                    const auto a = grid.Point(i), b = grid.Point(i+step), c = grid.Point(i+n*step);
                    const auto normal = Vector3::Normalize(Vector3::Cross(b-a,c-a));
                    const bool steep = slope && normal.y < std::cos(Math::ToRadians(angle));
                    if (!steep && !wire)
                    {
                        continue;
                    }
                    const auto color = steep ? IM_COL32(255,86,44,230) : IM_COL32(180,230,245,95);
                    world.Line(a,b,color);
                    world.Line(a,c,color);
                    if (steep)
                    {
                        world.Line(b,c,color);
                    }
                }
            }
        }
        if (sea)
        {
            for (int i = -8; i <= 8; ++i)
            {
                const float x = grid.width*i/16, z = grid.depth*i/16;
                world.Line(Vector3(x,seaLevel,-grid.depth/2),Vector3(x,seaLevel,grid.depth/2),IM_COL32(55,170,255,160));
                world.Line(Vector3(-grid.width/2,seaLevel,z),Vector3(grid.width/2,seaLevel,z),IM_COL32(55,170,255,160));
            }
        }
    }
};
}
