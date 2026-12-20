#include "Environment/OceanHeightMap.h"
#include <algorithm>
#include <cmath>

namespace toy {

std::shared_ptr<OceanHeightMap> OceanHeightMap::Create(std::span<const Polygon> triangles)
{
    auto map = std::make_shared<OceanHeightMap>();
    std::vector<Rgba8> pixels;
    if (!Rasterize(triangles, *map, pixels))
    {
        return {};
    }
    map->texture = std::make_shared<Texture>();
    if (!map->texture->CreateFromPixels(pixels.data(), Resolution, Resolution, true))
    {
        return {};
    }
    return map;
}

bool OceanHeightMap::Rasterize(std::span<const Polygon> triangles, OceanHeightMap& map,
                               std::vector<Rgba8>& pixels)
{
    if (triangles.empty())
    {
        return false;
    }
    Vector3 lo = triangles.front().a, hi = lo;
    for (const auto& t : triangles)
    {
        for (const auto& p : {t.a, t.b, t.c})
        {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            {
                return false;
            }
            lo.x = std::min(lo.x, p.x);
            lo.y = std::min(lo.y, p.y);
            lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x);
            hi.y = std::max(hi.y, p.y);
            hi.z = std::max(hi.z, p.z);
        }
    }
    const auto size = hi - lo;
    if (size.x <= 0 || size.z <= 0 || !std::isfinite(size.x + size.y + size.z))
    {
        return false;
    }
    map.origin = Vector2(lo.x, lo.z);
    map.extent = Vector2(size.x, size.z);
    map.minHeight = lo.y;
    map.heightRange = size.y;
    pixels.assign(Resolution * Resolution, Rgba8{0, 0, 0, 255});

    // 各三角形の外接矩形内だけを走査し、重なる地形は最上面を採用する。
    const auto pixel = [](double delta, double range) { return delta / range * Resolution - .5; };
    bool covered = false;
    for (const auto& t : triangles)
    {
        const double ax = pixel(t.a.x - lo.x, size.x), az = pixel(t.a.z - lo.z, size.z);
        const double bx = pixel(t.b.x - lo.x, size.x), bz = pixel(t.b.z - lo.z, size.z);
        const double cx = pixel(t.c.x - lo.x, size.x), cz = pixel(t.c.z - lo.z, size.z);
        const double det = (bx-ax)*(cz-az) - (bz-az)*(cx-ax);
        if (std::abs(det) < 1.e-10)
        {
            continue;
        }
        const int x0 = int(std::ceil(std::min({ax,bx,cx})));
        const int x1 = int(std::floor(std::max({ax,bx,cx})));
        const int z0 = int(std::ceil(std::min({az,bz,cz})));
        const int z1 = int(std::floor(std::max({az,bz,cz})));
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                const double u = ((x-ax)*(cz-az) - (z-az)*(cx-ax)) / det;
                const double v = ((bx-ax)*(z-az) - (bz-az)*(x-ax)) / det;
                if (u < -1.e-8 || v < -1.e-8 || u+v > 1.00000001)
                {
                    continue;
                }
                const double y = t.a.y + u*(t.b.y-t.a.y) + v*(t.c.y-t.a.y);
                const double h = size.y > 0 ? (y-lo.y)/size.y : 0;
                const int code = int(std::lround(std::clamp(h, 0., 1.) * 65535.));
                auto& p = pixels[z * Resolution + x];
                if (p[2] && code <= p[0]*256 + p[1])
                {
                    continue;
                }
                p = {std::uint8_t(code >> 8), std::uint8_t(code & 255), 255, 255};
                covered = true;
            }
        }
    }
    return covered;
}

} // namespace toy
