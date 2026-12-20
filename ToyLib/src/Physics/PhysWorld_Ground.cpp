//=============================================================================
// PhysWorld_Ground.cpp
//  地面問い合わせ（Collider床 + Terrain）
//=============================================================================
#include "Physics/PhysWorld.h"

#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Engine/Core/Actor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace toy {

//=============================================================
// 内部ヘルパー：OBB軸の正規化＋上向き法線統一
//=============================================================
// 地面の向きを調べる前に各軸を単位長に揃え、長さがほぼ 0 の軸には基底ベクトルを使う。
static inline void NormalizeAxes_Up(const OBB& obb, Vector3& ax, Vector3& ay, Vector3& az)
{
    ax = obb.axisX;
    ay = obb.axisY;
    az = obb.axisZ;

    if (ax.LengthSq() > Math::NearZeroEpsilon)
    {
        ax.Normalize();
    }
    else
    {
        ax = Vector3::UnitX;
    }
    if (ay.LengthSq() > Math::NearZeroEpsilon)
    {
        ay.Normalize();
    }
    else
    {
        ay = Vector3::UnitY;
    }
    if (az.LengthSq() > Math::NearZeroEpsilon)
    {
        az.Normalize();
    }
    else
    {
        az = Vector3::UnitZ;
    }

    // 上向きに統一
    if (Vector3::Dot(ay, Vector3::UnitY) < 0.0f)
    {
        ay *= -1.0f;
    }
}

//=============================================================
// 内部ヘルパー：Collider床の「OBB上面」を XZ でサンプルして GroundHit を作る
//  - 成功したら true
//  - startY/endY の区間内だけを許可（RayDown / SweepDown で共通）
//=============================================================
namespace {
constexpr float kFloorEdge = .01f;
struct FloorTop
{
    Vector3 ax, ay, az, topC, radius;

    bool Prepare(const ColliderComponent* c, float cosMaxSlope)
    {
        return c && c->GetEnabled() && Load(c) && ay.y >= cosMaxSlope;
    }

    bool Load(const ColliderComponent* c)
    {
        const auto* bv = c->GetBoundingVolume();
        if (!bv)
        {
            return false;
        }
        const auto obb = bv->GetOBB();
        if (!obb)
        {
            return false;
        }
        NormalizeAxes_Up(*obb, ax, ay, az);
        radius = obb->radius;
        topC = obb->pos + ay * radius.y;
        return true;
    }

    bool Sample(const ColliderComponent* c, float x, float z, float startY, float endY,
                GroundHit& outHit) const
    {
        // (x,z) を上面座標( ax, az )へ
        const Vector3 p(x, topC.y, z);
        const Vector3 d = p - topC;

        const float u = Vector3::Dot(d, ax);
        const float v = Vector3::Dot(d, az);

        const float eps = kFloorEdge;
        if (fabsf(u) > radius.x + eps || fabsf(v) > radius.z + eps)
        {
            return false;
        }

        // 上面平面上の y
        const float y = topC.y + ax.y * u + az.y * v;

        // 区間外
        if (y > startY || y < endY)
        {
            return false;
        }

        outHit.hit      = true;
        outHit.y        = y;
        outHit.pos      = Vector3(x, y, z);
        outHit.normal   = ay;
        outHit.source   = GroundSource::Collider;
        outHit.collider = c->GetHandle();

        // distance は呼び出し側の定義に合わせてセット（RayDownのとき使う）
        outHit.distance = std::max(0.0f, startY - y);

        return true;
    }
};
// XZ grid. Clamp distant coordinates into edge cells instead of overflowing.
constexpr float kCellSize = 4.f;
int Cell(float x)
{
    if (!std::isfinite(x))
    {
        return 0;
    }
    return static_cast<int>(std::floor(std::clamp(x / kCellSize, -1.e8f, 1.e8f)));
}

uint64_t CellKey(int x, int z)
{
    return (uint64_t(uint32_t(x)) << 32) | uint32_t(z);
}
} // namespace

void ColliderRegistry::RefreshGround(Slot& slot)
{
    if (!slot.collider->HasFlag(C_GROUND))
    {
        return SetCells(slot, {});
    }

    // Invert FloorTop::Sample's XZ projection. A tilted box's world AABB
    // can be narrower than the accepted region. Include the edge tolerance.
    const Cells global{.global = true};
    FloorTop top;
    if (!top.Load(slot.collider))
    {
        return SetCells(slot, global);
    }
    const auto& a = top.ax;
    const auto& b = top.az;
    const float det = std::abs(a.x * b.z - a.z * b.x);
    if (!(det > .1f))
    {
        return SetCells(slot, global);
    }
    const float u = std::abs(top.radius.x) + kFloorEdge + .001f;
    const float v = std::abs(top.radius.z) + kFloorEdge + .001f;
    const float dx = (std::abs(b.z) * u + std::abs(a.z) * v) / det;
    const float dz = (std::abs(b.x) * u + std::abs(a.x) * v) / det;
    const auto& p = top.topC;
    if (!std::isfinite(dx + dz) || !std::isfinite(p.x) || !std::isfinite(p.z))
    {
        return SetCells(slot, global);
    }
    Cells cells{Cell(p.x - dx), Cell(p.x + dx), Cell(p.z - dz), Cell(p.z + dz)};
    const int64_t area = int64_t(cells.right - cells.left + 1) * (cells.farZ - cells.nearZ + 1);
    SetCells(slot, area > 64 ? global : cells);
}

void ColliderRegistry::SetCells(Slot& slot, Cells cells)
{
    if (slot.cells == cells)
    {
        return;
    }
    const auto insert = [&slot](Bucket& bucket) {
        auto pos = std::lower_bound(bucket.begin(), bucket.end(), slot.id,
            [](const Slot* item, uint64_t id) { return item->id < id; });
        bucket.insert(pos, &slot);
    };
    const auto update = [&](Cells range, bool add) {
        if (range.global)
        {
            if (add)
            {
                insert(mLargeFloors);
            }
            else
            {
                std::erase(mLargeFloors, &slot);
            }
            return;
        }
        for (int x = range.left; x <= range.right; ++x)
        {
            for (int z = range.nearZ; z <= range.farZ; ++z)
            {
                const auto key = CellKey(x, z);
                if (add)
                {
                    insert(mFloorCells[key]);
                }
                else
                {
                    auto it = mFloorCells.find(key);
                    std::erase(it->second, &slot);
                    if (it->second.empty())
                    {
                        mFloorCells.erase(it);
                    }
                }
            }
        }
    };
    update(slot.cells, false);
    update(cells, true);
    slot.cells = cells;
}

std::span<ColliderRegistry::Slot* const> ColliderRegistry::GroundCandidates(
    std::span<const Vector3> points, Bucket& scratch) const
{
    // Buckets remain in registration order even when moving floors re-enter.
    // Borrow a single bucket directly, merging only when the query spans several.
    const Bucket* first = mLargeFloors.empty() ? nullptr : &mLargeFloors;
    std::array<uint64_t, 5> keys{};
    size_t count = 0;
    for (const auto& point : points)
    {
        const auto key = CellKey(Cell(point.x), Cell(point.z));
        if (std::find(keys.begin(), keys.begin() + count, key) != keys.begin() + count)
        {
            continue;
        }
        if (count < keys.size())
        {
            keys[count++] = key;
        }
        const auto it = mFloorCells.find(key);
        if (it == mFloorCells.end())
        {
            continue;
        }
        if (!first)
        {
            first = &it->second;
            continue;
        }
        if (scratch.empty())
        {
            scratch = *first;
        }
        scratch.insert(scratch.end(), it->second.begin(), it->second.end());
    }
    if (!first)
    {
        return {};
    }
    if (scratch.empty())
    {
        return *first;
    }
    std::sort(scratch.begin(), scratch.end(), [](auto* a, auto* b) { return a->id < b->id; });
    scratch.erase(std::unique(scratch.begin(), scratch.end()), scratch.end());
    return scratch;
}

bool GroundQueries::TryGetColliderTopHitAtXZ(const ColliderComponent* c,
                                             float x,
                                             float z,
                                             float startY,
                                             float endY,
                                             float cosMaxSlope,
                                             GroundHit& outHit) const
{
    outHit = GroundHit{};

    FloorTop top;
    return top.Prepare(c, cosMaxSlope) && top.Sample(c, x, z, startY, endY, outHit);
}

void GroundQueries::SampleFloorColliders(const FootPoints& points, float startY, float endY,
                                         ColliderFilter filter, const ColliderComponent* foot,
                                         FootHits& hits) const
{
    const float cosMaxSlope = cosf(Math::ToRadians(mMaxGroundSlopeDeg));
    // Each moving collider has one current top face for all five support points.
    ColliderRegistry::Bucket scratch;
    for (const auto* slot : mRegistry.GroundCandidates(points, scratch))
    {
        const auto* c = slot->collider;
        if (c == foot || !filter.Matches(c->GetFlags()))
        {
            continue;
        }
        FloorTop top;
        if (!top.Prepare(c, cosMaxSlope))
        {
            continue;
        }
        for (size_t i = 0; i < points.size(); ++i)
        {
            GroundHit h;
            if (top.Sample(c, points[i].x, points[i].z, startY, endY, h) &&
                (!hits[i].hit || h.y > hits[i].y))
            {
                hits[i] = h;
            }
        }
    }

}

//=============================================================
// 内部ヘルパー：Terrain も含めて「最良（best）」を更新
//=============================================================
static inline void UpdateBestByHigherY(const GroundHit& candidate, bool& found, float& bestY, GroundHit& bestHit)
{
    if (!candidate.hit)
    {
        return;
    }
    if (!found || candidate.y > bestY)
    {
        found  = true;
        bestY  = candidate.y;
        bestHit = candidate;
    }
}

//=============================================================================
// 任意XZに対して「最も高い地面」を取得（Collider + Terrain）
//  傾いた床の高さを反映するため、OBB の上面をサンプリングする。
//=============================================================================
bool GroundQueries::HighestAt(const Vector3& pos, GroundHit& outHit, const Actor* ignore) const
{
    ++mStats.ground;
    outHit = GroundHit{};

    bool  found = false;
    float bestY = -FLT_MAX;
    GroundHit bestHit;

    const float cosMaxSlope = cosf(Math::ToRadians(mMaxGroundSlopeDeg));

    // Collider床：上面サンプル
    ColliderRegistry::Bucket scratch;
    for (const auto* slot : mRegistry.GroundCandidates(std::span(&pos, 1), scratch))
    {
        const auto* c = slot->collider;
        if (ignore && c && c->GetOwner() == ignore)
        {
            continue;
        }
        GroundHit h;
        // ここは上下区間の制約が無い用途なので広めに取る
        const float startY = +FLT_MAX;
        const float endY   = -FLT_MAX;

        if (TryGetColliderTopHitAtXZ(c, pos.x, pos.z, startY, endY, cosMaxSlope, h))
        {
            UpdateBestByHigherY(h, found, bestY, bestHit);
        }
    }

    // Terrain
    GroundHit th;
    if (mTerrain.HighestAt(pos, th))
    {
        UpdateBestByHigherY(th, found, bestY, bestHit);
    }

    if (!found)
    {
        return false;
    }

    outHit = bestHit;
    // pos.xz を揃える（Terrain側が別posを持つことがあるなら）
    outHit.pos.x = pos.x;
    outHit.pos.z = pos.z;
    return true;
}

//=============================================================================
// 下向きレイ（垂直線分）で「一番近い床」を取る
//  - origin -> origin.y - maxDist
//  - 返り値の best は “dist が最小”
//=============================================================================
bool GroundQueries::RayDown(const Vector3& origin,
                            float maxDist,
                            ColliderFilter filter,
                            GroundHit& outHit) const
{
    ++mStats.ground;
    outHit = GroundHit{};
    if (maxDist <= 0.0f)
    {
        return false;
    }

    const float endY = origin.y - maxDist;

    bool found = false;
    float bestDist = FLT_MAX;

    const float cosMaxSlope = cosf(Math::ToRadians(mMaxGroundSlopeDeg));

    // Collider床
    ColliderRegistry::Bucket scratch;
    for (const auto* slot : mRegistry.GroundCandidates(std::span(&origin, 1), scratch))
    {
        const auto* c = slot->collider;
        if (!c || !c->GetEnabled())
        {
            continue;
        }
        if (!filter.Matches(c->GetFlags()))
        {
            continue;
        }

        GroundHit h;
        if (!TryGetColliderTopHitAtXZ(c, origin.x, origin.z, origin.y, endY, cosMaxSlope, h))
        {
            continue;
        }

        const float dist = origin.y - h.y;
        if (dist < 0.0f || dist > bestDist)
        {
            continue;
        }

        bestDist = dist;
        h.distance = dist;

        outHit = h;
        found = true;
    }

    // Terrain
    GroundHit th;
    if (mTerrain.Below(origin, origin.y, th))
    {
        if (th.y <= origin.y && th.y >= endY)
        {
            const float dist = origin.y - th.y;
            if (!found || dist < bestDist)
            {
                th.distance = dist;
                outHit = th;
                found = true;
            }
        }
    }

    return found;
}

//=============================================================================
// 縦スイープ（startY -> endY）で「最も高い床」を取る
//  - 返り値の best は “y が最大”
//=============================================================================
bool GroundQueries::SweepDown(float startY,
                              float endY,
                              float x,
                              float z,
                              ColliderFilter filter,
                              GroundHit& outHit,
                              const ColliderComponent* ignore) const
{
    ++mStats.ground;
    outHit = GroundHit{};
    if (endY > startY)
    {
        return false;
    }

    bool  found = false;
    float bestY = -FLT_MAX;
    GroundHit bestHit;

    const float cosMaxSlope = cosf(Math::ToRadians(mMaxGroundSlopeDeg));

    // Collider床
    const Vector3 point(x, startY, z);
    ColliderRegistry::Bucket scratch;
    for (const auto* slot : mRegistry.GroundCandidates(std::span(&point, 1), scratch))
    {
        const auto* c = slot->collider;
        if (!c || c == ignore)
        {
            continue;
        }
        if (!c->GetEnabled())
        {
            continue;
        }
        if (!filter.Matches(c->GetFlags()))
        {
            continue;
        }

        GroundHit h;
        if (!TryGetColliderTopHitAtXZ(c, x, z, startY, endY, cosMaxSlope, h))
        {
            continue;
        }

        UpdateBestByHigherY(h, found, bestY, bestHit);
    }

    // Terrain
    {
        Vector3 pos(x, startY, z);
        GroundHit th;
        if (mTerrain.Below(pos, startY, th))
        {
            if (th.y <= startY && th.y >= endY)
            {
                UpdateBestByHigherY(th, found, bestY, bestHit);
            }
        }
    }

    if (!found)
    {
        return false;
    }
    outHit = bestHit;
    return true;
}

} // namespace toy
