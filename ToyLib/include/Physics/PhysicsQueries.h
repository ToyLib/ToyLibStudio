#pragma once
#include "Physics/ColliderRegistry.h"

#include "Utils/MathUtil.h"
#include "Physics/ColliderFlags.h"
#include "Asset/Geometry/Polygon.h"

#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace toy {

//=============================================================================
// 接地位置の取得元。地面の高さと併せて、どの形状に接地したかを区別する。
//=============================================================================
enum class GroundSource
{
    None,
    Collider, // C_GROUND を持つ Collider（床）のヒット
    Terrain   // 地形ポリゴン（Polygon）から算出した高さ
};

// GroundHit:
//  - y        : ヒットした地面の高さ
//  - distance : startY から地面までの距離（下方向）。すでに潜っている場合は 0
//  - pos      : (x, y, z) のヒット位置
//  - normal   : 地形なら法線。Collider床は基本 UnitY（または床面法線）
struct GroundHit
{
    bool hit{};

    float y{-FLT_MAX};
    float distance{FLT_MAX};

    Vector3 pos{};
    Vector3 normal{Vector3::UnitY};

    GroundSource source{GroundSource::None};
    ColliderHandle collider;
};

//=============================================================================
// Ray / Raycast
//=============================================================================
struct Ray
{
    Vector3 start{};
    Vector3 dir{Vector3::UnitZ}; // 正規化前提（コンストラクタで正規化する）

    Ray() = default;

    Ray(const Vector3& s, const Vector3& d)
        : start(s)
        , dir(d)
    {
        if (dir.LengthSq() > Math::NearZeroEpsilon)
        {
            dir.Normalize();
        }
        else
        {
            dir = Vector3::UnitZ;
        }
    }
};

struct RaycastHit
{
    bool hit{};

    Vector3 point{};  // ヒット位置（ワールド）
    Vector3 normal{Vector3::UnitY}; // ヒット面法線（ワールド・正規化）
    float   distance{};

    ColliderHandle collider;
};

// Ray vs triangle (Möller–Trumbore)
bool IntersectRayTriangle(const Ray& ray,
                          const Vector3& v0,
                          const Vector3& v1,
                          const Vector3& v2,
                          float& outT);

//=============================================================================
// 視界クエリ（センサー用途）
//=============================================================================
struct ViewQueryDesc
{
    Vector3 origin{};
    Vector3 forward{Vector3::UnitZ}; // 内部で正規化

    float fovRad{Math::ToRadians(90.0f)};
    float maxDist{30.0f};

    ColliderFilter filter{};

    // 遮蔽（LOS）
    bool         requireLOS{true};
    uint32_t     losBlockMask{};        // 壁など遮蔽物のマスク
    class Actor* ignoreActor{};  // 自分など（遮蔽判定でも除外）

    // 近接オーバーライド
    float nearOverrideDist{2.0f};
    bool  nearOverrideRequireLOS{};
};

// 距離と角度は検知時の値。対象の寿命は延長しない。
struct ViewQueryHit
{
    float dist{};
    float cosAngle{-1.0f};

    ColliderHandle collider;
};

//=============================================================================
// 地形グリッド（任意：地形探索の高速化）
//=============================================================================
struct TerrainGrid
{
    bool enabled{};

    // origin.x = minX, origin.y = minZ
    Vector2 origin{};
    float   cellSize{10.0f};

    int cols{};
    int rows{};

    // 各セルに「地形ポリゴンのインデックス」一覧を持つ
    std::vector<std::vector<int>> cells;

    void Clear()
    {
        enabled  = false;
        origin   = Vector2::Zero;
        cellSize = 10.0f;
        cols = 0;
        rows = 0;
        cells.clear();
    }

    bool IsValidCell(int cx, int cz) const
    {
        return (cx >= 0 && cx < cols && cz >= 0 && cz < rows);
    }

    int CellIndex(int cx, int cz) const
    {
        return cz * cols + cx;
    }
};

// 1 フレーム中の実行回数。移動後の再判定も含む。
struct PhysicsStats
{
    uint64_t candidates{}, narrowTests{}, contacts{}, pushbacks{};
    uint64_t rays{}, spheres{}, ground{}, views{};
};

// 地形ポリゴンから指定位置で最も高い面や、高さの上限を満たす面を探す。
class TerrainCollision
{
public:
    size_t PolygonCount() const { return mTerrainPolygons.size(); }
    int Columns() const { return mTerrainGrid.cols; }
    int Rows() const { return mTerrainGrid.rows; }
    bool CastSegment(const Vector3& start, const Vector3& end, Vector3& point) const;
    void SetPolygons(const std::vector<Polygon>& polys);
    bool HighestAt(const Vector3& pos, GroundHit& outHit) const;
    bool Below(const Vector3& pos, float maxY, GroundHit& outHit) const;

private:
    bool    IsInPolygon(const Polygon* pl, const Vector3& p) const;
    float   PolygonHeight(const Polygon* pl, const Vector3& p) const;
    Vector3 PolygonNormal(const Polygon& pl) const;
    std::vector<Polygon> mTerrainPolygons;
    TerrainGrid          mTerrainGrid{};
};

// 地形と床コライダーを合わせて調べ、足元の高さや落下中の接地点を求める。
class GroundQueries
{
public:
    bool IsWalkable(const GroundHit& hit) const
    {
        return hit.normal.y >= std::cos(Math::ToRadians(mMaxGroundSlopeDeg));
    }

    GroundQueries(const ColliderRegistry& registry, const TerrainCollision& terrain, PhysicsStats& stats)
        : mRegistry(registry), mStats(stats), mTerrain(terrain) {}

    bool HighestAt(const Vector3& pos, GroundHit& outHit, const Actor* ignore = nullptr) const;

    bool RayDown(const Vector3& origin,
                 float maxDist,
                 ColliderFilter filter,
                 GroundHit& outHit) const;

    bool SweepDown(float startY,
                   float endY,
                   float x,
                   float z,
                   ColliderFilter filter,
                   GroundHit& outHit,
                   const ColliderComponent* ignore) const;

    //=============================================================
    // Foot ground sampling  ※Gravity から呼ぶ
    //=============================================================
    bool SampleFoot(const ColliderComponent* foot,
                    ColliderFilter filter,
                    GroundHit& outHit, Vector3 offset = Vector3::Zero,
                    float maxSurfaceY = FLT_MAX) const;

private:
    const ColliderRegistry& mRegistry;
    PhysicsStats& mStats;
    const TerrainCollision& mTerrain;
    using FootPoints = std::array<Vector3, 5>;
    using FootHits = std::array<GroundHit, 5>;
    void SampleFloorColliders(const FootPoints& points, float startY, float endY,
                              ColliderFilter filter, const ColliderComponent* foot,
                              FootHits& hits) const;

    bool TryGetColliderTopHitAtXZ(const ColliderComponent* c,
                                  float x,
                                  float z,
                                  float startY,
                                  float endY,
                                  float cosMaxSlope,
                                  GroundHit& outHit) const;
    float mMaxGroundSlopeDeg{45.0f}; // steeper than this is not "ground"
    int   mMinSupportSamples{3};     // out of 5
    float mFootSampleInset{0.03f}; // shrink sample from edge
    float mGroundEpsY{0.02f}; // tolerance
};

// シーンに登録されたコライダーを対象に、物理判定に必要な空間検索を行う。
class PhysicsQueries
{
public:
    PhysicsQueries(const ColliderRegistry& registry, PhysicsStats& stats)
        : mRegistry(registry), mStats(stats) {}
    std::vector<ColliderHandle> OverlapSphere(const Vector3& center, float radius,
                                              ColliderFilter filter = {}) const;
    bool CastWall(const Vector3& start,
                  const Vector3& end,
                  ColliderFilter filter,
                  const Actor* ignoreActor,
                  float cosFloorLike,          // 例: cos(45deg)=0.707
                  Vector3& outHitPos,
                  Vector3& outHitNormal) const;


    bool Raycast(const Vector3& origin,
                 const Vector3& dir,
                 float maxDist,
                 ColliderFilter filter,
                 RaycastHit& outHit) const;

    //-------------------------------------------------------------------------
    // View query
    //-------------------------------------------------------------------------
    void View(const ViewQueryDesc& desc,
              std::vector<ViewQueryHit>& outHits) const;

private:
    const ColliderRegistry& mRegistry;
    PhysicsStats& mStats;
    bool IntersectRayOBB(const Ray& ray,
                         const struct OBB* obb,
                         float& outT) const;

    bool IntersectRayOBB_WithNormal(const Ray& ray,
                                    const struct OBB* obb,
                                    float& outT,
                                    Vector3& outNormal) const;
};
} // namespace toy
