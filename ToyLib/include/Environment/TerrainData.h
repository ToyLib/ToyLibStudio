#pragma once

#include "Asset/Geometry/VertexArray.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace toy {

// Row zero is the +Z edge, matching the scene editor's top view.
struct TerrainData
{
    bool operator==(const TerrainData&) const = default;
    float width{200}, depth{200};
    unsigned resolution{129};
    std::vector<float> heights;

    void Validate() const
    {
        if (!(width >= 1 && width <= 10000 && depth >= 1 && depth <= 10000) ||
            resolution < 2 || resolution > 257 || heights.size() != resolution*resolution ||
            !std::all_of(heights.begin(), heights.end(), [](float y) { return std::abs(y) <= 100000; }))
        {
            throw std::runtime_error("Invalid terrain dimensions or heights");
        }
    }

    // Fractional column and row, clamped to the terrain edges.
    float SampleGrid(float u, float v) const
    {
        u = std::clamp(u,0.f,float(resolution-1));
        v = std::clamp(v,0.f,float(resolution-1));
        const unsigned x = std::min(unsigned(u),resolution-2);
        const unsigned z = std::min(unsigned(v),resolution-2);
        const float dx = u-x, dz = v-z;
        const unsigned i = z*resolution+x;
        const float a = heights[i], b = heights[i+1];
        const float c = heights[i+resolution], d = heights[i+resolution+1];
        return dx+dz <= 1
                         ? a+(b-a)*dx+(c-a)*dz
                         : d+(c-d)*(1-dx)+(b-d)*(1-dz);
    }

    // Sample the two triangles of the old grid so resizing keeps the surface at shared points.
    TerrainData Resized(float newWidth, float newDepth, unsigned n) const
    {
        Validate();
        if (n < 2 || n > 257)
        {
            throw std::runtime_error("Invalid terrain resolution");
        }
        TerrainData result{newWidth,newDepth,n,std::vector<float>(n*n)};
        result.Validate();
        const float step = float(resolution-1)/(n-1);
        for (unsigned row = 0; row < n; ++row)
        {
            for (unsigned col = 0; col < n; ++col)
            {
                const float u = col*step, v = row*step;
                result.heights[row*n+col] = SampleGrid(u,v);
            }
        }
        return result;
    }

    Vector3 Point(unsigned i) const
    {
        const float step = 1.f/(resolution-1);
        return Vector3(((i%resolution)*step-.5f)*width, heights[i], (.5f-(i/resolution)*step)*depth);
    }

    std::vector<unsigned> Indices() const
    {
        std::vector<unsigned> result;
        const unsigned n = resolution;
        result.reserve(6*(n-1)*(n-1));
        for (unsigned row = 0; row+1 < n; ++row)
        {
            for (unsigned col = 0; col+1 < n; ++col)
            {
                const unsigned a = row*n+col;
                result.insert(result.end(), {a,a+1,a+n, a+n,a+1,a+n+1});
            }
        }
        return result;
    }

    std::shared_ptr<VertexArray> Geometry(float repeatX, float repeatZ, float normalStrength = 1.f) const
    {
        Validate();
        auto indices = Indices();
        const unsigned count = resolution*resolution;
        std::vector<float> positions, normals, uv;
        positions.reserve(3*count);
        normals.reserve(3*count);
        uv.reserve(2*count);
        std::vector<Vector3> sums(count,Vector3::Zero);
        for (size_t i = 0; i < indices.size(); i += 3)
        {
            auto a = indices[i], b = indices[i+1], c = indices[i+2];
            auto normal = Vector3::Cross(Point(b)-Point(a),Point(c)-Point(a));
            for (auto j : {a,b,c})
            {
                sums[j] += normal;
            }
            // +Z view space uses the opposite winding to the normal cross product.
            std::swap(indices[i+1],indices[i+2]);
        }
        for (unsigned i = 0; i < count; ++i)
        {
            const auto p = Point(i);
            // Exaggerate slopes for shading only, keeping positions and brush hits unchanged.
            sums[i].x *= normalStrength;
            sums[i].z *= normalStrength;
            const auto n = Vector3::Normalize(sums[i]);
            positions.insert(positions.end(), {p.x,p.y,p.z});
            normals.insert(normals.end(), {n.x,n.y,n.z});
            uv.push_back(repeatX*(i%resolution)/(resolution-1));
            uv.push_back(repeatZ*(i/resolution)/(resolution-1));
        }
        return std::make_shared<VertexArray>(count,positions.data(),normals.data(),uv.data(),
                                              static_cast<unsigned int>(indices.size()),indices.data());
    }
};
} // namespace toy
