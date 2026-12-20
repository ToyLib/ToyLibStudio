#pragma once

#include "Environment/TerrainData.h"
#include <optional>

namespace terrain_designer {

// The ray is parameterized by view-space depth, including the off-center projection.
inline std::optional<Vector3> PickTerrain(const toy::TerrainData& grid, Vector3 eye,
    const Matrix4& view, const Matrix4& projection, float ndcX, float ndcY, float nearZ, float farZ)
{
    const auto& p = projection.mat;
    const float x = (ndcX-p[2][0])/p[0][0], y = (ndcY-p[2][1])/p[1][1];
    const auto& m = view.mat;
    auto component = [&](int i) { return x*m[i][0]+y*m[i][1]+m[i][2]; };
    const Vector3 ray(component(0),component(1),component(2));
    const int n = int(grid.resolution)-1;
    const float u = (.5f+eye.x/grid.width)*n, v = (.5f-eye.z/grid.depth)*n;
    const float du = ray.x/grid.width*n, dv = -ray.z/grid.depth*n;

    // Clip to the grid, then split at rows, columns and triangle diagonals.
    auto clip = [&](float start, float delta) {
        if (delta == 0)
        {
            return start >= 0 && start <= n;
        }
        const float a = -start/delta, b = (n-start)/delta;
        nearZ = std::max(nearZ,std::min(a,b));
        farZ = std::min(farZ,std::max(a,b));
        return nearZ <= farZ;
    };
    if (grid.heights.empty() || !clip(u,du) || !clip(v,dv))
    {
        return {};
    }
    std::vector<float> cuts;
    cuts.reserve(4*n+1);
    auto split = [&](float start, float delta, int count) {
        if (delta == 0)
        {
            return;
        }
        for (int i = 1; i < count; ++i)
        {
            const float t = (i-start)/delta;
            if (nearZ < t && t < farZ)
            {
                cuts.push_back(t);
            }
        }
    };
    split(u,du,n);
    split(v,dv,n);
    split(u+v,du+dv,2*n);
    std::sort(cuts.begin(),cuts.end());
    cuts.push_back(farZ);

    // Height difference is linear inside each triangle. Only pick front faces.
    auto gap = [&](float t) { return eye.y+ray.y*t-grid.SampleGrid(u+du*t,v+dv*t); };
    float previous = nearZ, above = gap(previous);
    for (float t : cuts)
    {
        const float next = gap(t);
        if (above >= 0 && next <= 0 && above > next)
        {
            return eye+ray*(previous+(t-previous)*(above/(above-next)));
        }
        previous = t;
        above = next;
    }
    return {};
}
} // namespace terrain_designer
