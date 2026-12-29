//=============================================================================
// PhysWorld_GroundSample.cpp  (NEW)
//=============================================================================
#include "Physics/PhysWorld.h"

#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Engine/Core/Actor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace toy {

//-----------------------------------------------------------------------------
// Foot sample points: OBB姿勢を考慮した「下面5点」（＋型）
//-----------------------------------------------------------------------------
static std::array<Vector3, 5> FootSamplePoints(const OBB& obb, float inset)
{
    // 軸は必ず正規化（入ってないと距離が狂う）
    Vector3 ax = obb.axisX;
    Vector3 az = obb.axisZ;

    if (ax.LengthSq() > Math::NearZeroEpsilon)
    {
        ax.Normalize();
    }
    else
    {
        ax = Vector3::UnitX;
    }
    if (az.LengthSq() > Math::NearZeroEpsilon)
    {
        az.Normalize();
    }
    else
    {
        az = Vector3::UnitZ;
    }

    // サンプルの“基準XZ”は bottomCenter じゃなくて OBB中心XZ を使う
    // Y は Sample 側で startY を与えるので、ここでは 0 でOK
    const Vector3 base(obb.pos.x, 0.0f, obb.pos.z);

    const float rx = Math::Max(0.0f, obb.radius.x - inset);
    const float rz = Math::Max(0.0f, obb.radius.z - inset);

    // + 型：中心、左右、前後
    return {base, base + ax * rx, base - ax * rx, base + az * rz, base - az * rz};
}

// Actor の FootCollider を使って “斜面＆角落下” 対応の地面ヒットを返す
//  - 5点サンプル
//  - 斜面角がきつい（normal.y が小さい）→床扱いしない
//  - 有効サンプル数が少ない → 角（エッジ）落下扱い
//-----------------------------------------------------------------------------
bool GroundQueries::SampleFoot(const ColliderComponent* foot,
                               ColliderFilter filter,
                               GroundHit& outHit, Vector3 offset, float maxSurfaceY) const
{
    ++mStats.ground;
    outHit = GroundHit{};
    if (!foot)
    {
        return false;
    }

    auto obbSP = foot->GetBoundingVolume()->GetOBB();
    if (!obbSP)
    {
        return false;
    }

    OBB obb = *obbSP;
    obb.pos += offset;

    // ------------------------------------------------------------
    // 1) startY / maxDist を足サイズ基準で安全側に
    //    - bottom から 開始すると坂の上側を取りこぼす
    // ------------------------------------------------------------
    Vector3 ay = obb.axisY;
    if (ay.LengthSq() > Math::NearZeroEpsilon)
    {
        ay.Normalize();
    }
    else
    {
        ay = Vector3::UnitY;
    }

    // 足の上面中心からスタート（坂の上側を確実に拾う）
    const float startY = (obb.pos + ay * obb.radius.y).y + 0.10f;

    // 足の高さ(2*radius.y) + 余裕ぶん。短すぎる 1.0f をやめる
    const float maxDist = (obb.radius.y * 2.0f) + 1.0f;

    if (maxDist <= 0.f)
    {
        return false;
    }
    const float endY = startY - maxDist;
    const FootPoints points = FootSamplePoints(obb, mFootSampleInset);
    FootHits hits{};
    // 探索の下端は維持し、乗り越えられない上面で足元の床が隠れるのを防ぐ。
    const float ceiling = std::min(startY, maxSurfaceY);
    SampleFloorColliders(points, ceiling, endY, filter, foot, hits);

    std::array<float, 5> heights{};
    size_t count = 0;
    for (size_t i = 0; i < points.size(); ++i)
    {
        auto& h = hits[i];
        GroundHit terrain;
        if (mTerrain.Below(points[i], std::min(startY + mGroundEpsY, maxSurfaceY), terrain) &&
            terrain.y <= startY + mGroundEpsY && terrain.y >= endY &&
            (!h.hit || terrain.y > h.y))
        {
            h = terrain;
            h.pos.x = points[i].x;
            h.pos.z = points[i].z;
            h.distance = std::max(0.f, startY - h.y);
        }
        if (h.hit && IsWalkable(h))
        {
            heights[count++] = h.y;
        }
        else
        {
            h = {};
        }
    }
    if (static_cast<int>(count) < mMinSupportSamples)
    {
        return false;
    }

    // 中心を優先し、中心がなければ高さの中央値を持つ最初の支持点を返す。
    if (hits.front().hit)
    {
        outHit = hits.front();
        return true;
    }
    std::sort(heights.begin(), heights.begin() + count);
    const float median = heights[count / 2];
    for (const auto& h : hits)
    {
        if (h.hit && h.y == median)
        {
            outHit = h;
            return true;
        }
    }
    return false;
}

} // namespace toy
