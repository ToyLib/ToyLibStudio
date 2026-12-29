//=============================================================================
// PhysWorld_Terrain.cpp
//=============================================================================
#include "Physics/PhysWorld.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace toy {
namespace {
constexpr float EdgeEpsilon = 1e-4f;

// 登録と検索で同じ丸めを使う。最大座標がちょうどセル境界なら最終セルに含める。
int Cell(float value, float origin, float size, int count)
{
    const float index = (value - origin) / size;
    return static_cast<int>(std::clamp(index, 0.f, static_cast<float>(count - 1)));
}
} // namespace

//=============================================================================
// Terrain polygon utilities
//=============================================================================
bool TerrainCollision::IsInPolygon(const Polygon* pl, const Vector3& p) const
{
    if (!pl)
    {
        return false;
    }

    auto Cross2D = [](const Vector3& a,
                      const Vector3& b,
                      const Vector3& c) -> float
    {
        const float abx = b.x - a.x;
        const float abz = b.z - a.z;
        const float acx = c.x - a.x;
        const float acz = c.z - a.z;
        return abx * acz - abz * acx;
    };

    const float c0 = Cross2D(pl->a, pl->b, p);
    const float c1 = Cross2D(pl->b, pl->c, p);
    const float c2 = Cross2D(pl->c, pl->a, p);

    const bool hasNeg = (c0 < -EdgeEpsilon) || (c1 < -EdgeEpsilon) || (c2 < -EdgeEpsilon);
    const bool hasPos = (c0 > EdgeEpsilon) || (c1 > EdgeEpsilon) || (c2 > EdgeEpsilon);

    return !(hasNeg && hasPos);
}

float TerrainCollision::PolygonHeight(const Polygon* pl, const Vector3& p) const
{
    const float wa =
        (pl->c.z - pl->a.z) * (pl->b.y - pl->a.y) -
        (pl->c.y - pl->a.y) * (pl->b.z - pl->a.z);

    const float wb =
        (pl->c.y - pl->a.y) * (pl->b.x - pl->a.x) -
        (pl->c.x - pl->a.x) * (pl->b.y - pl->a.y);

    const float wc =
        (pl->c.x - pl->a.x) * (pl->b.z - pl->a.z) -
        (pl->c.z - pl->a.z) * (pl->b.x - pl->a.x);

    if (fabsf(wc) < 1e-6f)
    {
        return pl->a.y;
    }

    return -(wa * (p.x - pl->a.x) + wb * (p.z - pl->a.z)) / wc + pl->a.y;
}

Vector3 TerrainCollision::PolygonNormal(const Polygon& pl) const
{
    const Vector3 e1 = pl.b - pl.a;
    const Vector3 e2 = pl.c - pl.a;

    Vector3 n = Vector3::Cross(e1, e2);

    if (n.LengthSq() > Math::NearZeroEpsilon)
    {
        n.Normalize();
    }
    else
    {
        n = Vector3::UnitY;
    }

    if (Vector3::Dot(n, Vector3::UnitY) < 0.0f)
    {
        n *= -1.0f;
    }

    return n;
}

//=============================================================================
// Ground (Terrain only)
//=============================================================================
bool TerrainCollision::HighestAt(const Vector3& pos, GroundHit& outHit) const
{
    return Below(pos, std::numeric_limits<float>::max(), outHit);
}

// 上下に重なる地形では、探索開始点より上の面を除いてから最高面を選ぶ。
bool TerrainCollision::Below(const Vector3& pos, float maxY, GroundHit& outHit) const
{
    outHit = GroundHit{};

    if (mTerrainPolygons.empty())
    {
        return false;
    }

    const Polygon* best = nullptr;
    float highestY = -std::numeric_limits<float>::max();
    auto consider = [&](const Polygon& poly) {
        if (IsInPolygon(&poly, pos))
        {
            const float y = PolygonHeight(&poly, pos);
            if (y <= maxY && y > highestY)
            {
                highestY = y;
                best = &poly;
            }
        }
    };

    const auto& grid = mTerrainGrid;
    if (!grid.enabled)
    {
        for (const auto& poly : mTerrainPolygons)
        {
            consider(poly);
        }
    }
    else
    {
        // 外周の許容範囲を残し、遠方の座標を端のセルに投影しない。
        const float size = grid.cellSize;
        const float x = pos.x - grid.origin.x;
        const float z = pos.z - grid.origin.y;
        if (!(x >= -size && x < (grid.cols + 1) * size &&
              z >= -size && z < (grid.rows + 1) * size))
        {
            return false;
        }
        const int cx = Cell(pos.x, grid.origin.x, size, grid.cols);
        const int cz = Cell(pos.z, grid.origin.y, size, grid.rows);
        for (int index : grid.cells[grid.CellIndex(cx, cz)])
        {
            consider(mTerrainPolygons[index]);
        }
    }

    if (!best)
    {
        return false;
    }
    outHit.hit = true;
    outHit.y = highestY;
    outHit.pos = Vector3(pos.x, highestY, pos.z);
    outHit.normal = PolygonNormal(*best);
    outHit.source = GroundSource::Terrain;
    return true;
}

// 地形を差し替え、指定位置の高さを調べるときに使う空間索引を作り直す。
// 線分を囲む地形セルだけを調べる。面の上下や傾斜に関係なく最初の交点を返す。
bool TerrainCollision::CastSegment(const Vector3& start, const Vector3& end, Vector3& point) const
{
    const float length = (end - start).Length();
    if (mTerrainPolygons.empty() || !(length * length > Math::NearZeroEpsilon))
    {
        return false;
    }
    const Ray ray(start, end - start);
    float nearest = length;
    bool found{};
    const auto test = [&](const Polygon& poly)
    {
        float distance{};
        if (IntersectRayTriangle(ray, poly.a, poly.b, poly.c, distance) && distance <= nearest)
        {
            nearest = distance;
            found = true;
        }
    };
    const auto& grid = mTerrainGrid;
    if (grid.enabled)
    {
        const int x0 = Cell(std::min(start.x, end.x), grid.origin.x, grid.cellSize, grid.cols);
        const int x1 = Cell(std::max(start.x, end.x), grid.origin.x, grid.cellSize, grid.cols);
        const int z0 = Cell(std::min(start.z, end.z), grid.origin.y, grid.cellSize, grid.rows);
        const int z1 = Cell(std::max(start.z, end.z), grid.origin.y, grid.cellSize, grid.rows);
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                for (int index : grid.cells[grid.CellIndex(x, z)])
                {
                    test(mTerrainPolygons[index]);
                }
            }
        }
    }
    else
    {
        for (const auto& poly : mTerrainPolygons)
        {
            test(poly);
        }
    }
    if (found)
    {
        point = start + ray.dir * nearest;
    }
    return found;
}

void TerrainCollision::SetPolygons(const std::vector<Polygon>& polys)
{
    mTerrainPolygons = polys;
    mTerrainGrid.Clear();

    if (mTerrainPolygons.empty())
    {
        return;
    }

    float minX =  std::numeric_limits<float>::max();
    float minZ =  std::numeric_limits<float>::max();
    float maxX = -std::numeric_limits<float>::max();
    float maxZ = -std::numeric_limits<float>::max();

    for (const auto& p : mTerrainPolygons)
    {
        minX = std::min(minX, std::min({ p.a.x, p.b.x, p.c.x }));
        minZ = std::min(minZ, std::min({ p.a.z, p.b.z, p.c.z }));
        maxX = std::max(maxX, std::max({ p.a.x, p.b.x, p.c.x }));
        maxZ = std::max(maxZ, std::max({ p.a.z, p.b.z, p.c.z }));
    }

    const float width  = std::max(0.001f, maxX - minX);
    const float depth  = std::max(0.001f, maxZ - minZ);
    const float areaXZ = width * depth;
    if (!std::isfinite(areaXZ))
    {
        return; // グリッドを使わず検索する。
    }

    const int targetPolysPerCell = 100;
    const int polyCount = static_cast<int>(mTerrainPolygons.size());

    const int targetCellCount =
        std::max(1, polyCount / targetPolysPerCell);

    const float targetCellArea =
        areaXZ / static_cast<float>(targetCellCount);

    float cellSize =
        std::sqrt(std::max(0.0001f, targetCellArea));

    // 離れた地形の間の空き領域だけで巨大なグリッドを確保しない。
    constexpr float maxCellsPerAxis = 512.0f;
    cellSize = std::max(Math::Clamp(cellSize, 1.0f, 50.0f), std::max(width, depth) / maxCellsPerAxis);

    const int cols = std::max(1, static_cast<int>(std::ceil(width / cellSize)));
    const int rows = std::max(1, static_cast<int>(std::ceil(depth / cellSize)));

    mTerrainGrid.enabled  = true;
    mTerrainGrid.origin   = Vector2(minX, minZ);
    mTerrainGrid.cellSize = cellSize;
    mTerrainGrid.cols     = cols;
    mTerrainGrid.rows     = rows;
    mTerrainGrid.cells.resize(static_cast<size_t>(cols * rows));

    for (int i = 0; i < polyCount; ++i)
    {
        const auto& p = mTerrainPolygons[i];

        const float pMinX = std::min({ p.a.x, p.b.x, p.c.x });
        const float pMaxX = std::max({ p.a.x, p.b.x, p.c.x });
        const float pMinZ = std::min({ p.a.z, p.b.z, p.c.z });
        const float pMaxZ = std::max({ p.a.z, p.b.z, p.c.z });

        // 外積の許容誤差を重心座標の誤差に換算する。負になり得る重みは最大2個。
        // 細長い三角形では固定幅の余白だと隣のセルから辺を拾えない。
        const float dx = pMaxX - pMinX;
        const float dz = pMaxZ - pMinZ;
        const float area2 = std::abs((p.b.x - p.a.x) * (p.c.z - p.a.z) -
                                     (p.b.z - p.a.z) * (p.c.x - p.a.x));
        const float error = EdgeEpsilon + 16.f * std::numeric_limits<float>::epsilon() * dx * dz;
        // 退化時も従来の隣接1セルまでに抑える。
        const auto margin = [&](float span) {
            return area2 > error ? std::min(cellSize, 2.f * error / area2 * span) : cellSize;
        };
        const float mx = margin(dx);
        const float mz = margin(dz);
        const int cx0 = Cell(pMinX - mx, minX, cellSize, cols);
        const int cx1 = Cell(pMaxX + mx, minX, cellSize, cols);
        const int cz0 = Cell(pMinZ - mz, minZ, cellSize, rows);
        const int cz1 = Cell(pMaxZ + mz, minZ, cellSize, rows);

        for (int cz = cz0; cz <= cz1; ++cz)
        {
            for (int cx = cx0; cx <= cx1; ++cx)
            {
                mTerrainGrid.cells[mTerrainGrid.CellIndex(cx, cz)].push_back(i);
            }
        }
    }
}

} // namespace toy
