#pragma once
#include <string>
#include <typeindex>
#include "Physics/CollisionRules.h"
#include "Physics/PhysicsQueries.h"

namespace toy {

// シーンのコライダーと地形を管理し、衝突の処理と空間検索の窓口を提供する。
class PhysWorld
{
public:
    // 地形データの登録は Terrain()、足元の高さや接地面の照会は Ground()、
    // レイなどによる衝突対象の検索は Queries() を使う。
    TerrainCollision& Terrain() { return mTerrain; }
    const TerrainCollision& Terrain() const { return mTerrain; }
    const GroundQueries& Ground() const { return mGround; }
    const PhysicsQueries& Queries() const { return mQueries; }


    // View を行ったワールドで使用直前に解決する。登録解除・再登録・無効化後は nullptr。
    const ColliderComponent* ResolveViewHit(const ViewQueryHit& hit) const;

    //-------------------------------------------------------------------------
    // Collider list management
    //-------------------------------------------------------------------------
    void AddCollider(ColliderComponent* c);
    void RemoveCollider(ColliderComponent* c);

    void SetCollisionRules(const CollisionRules& rules) { mRules = rules; }
    void BeginFrame() { mStats = {}; }
    void Step();

    struct ColliderInfo
    {
        uint64_t id;
        std::string owner;
        std::type_index ownerType;
        uint32_t flags;
        bool enabled, trigger;
        std::vector<uint64_t> contacts;
    };
    const PhysicsStats& Stats() const { return mStats; }
    std::vector<ColliderInfo> InspectColliders() const;

    void ResolveAfterMovement();

    bool ResolveCeiling(Actor* a,
                        uint32_t moverFlag,
                        uint32_t ceilingFlag,
                        Vector3& outPush) const;

    size_t GetColliderCount() const { return mRegistry.Items().size(); }
    bool HasCollider(const ColliderComponent* c) const;

private:
    //=============================================================
    // 押し出し優先度判定用: フレーム間の位置差分から「動いているか」を判定
    //  ・DirMoveComponent 等の速度ベース移動だけでなく、Behavior 系が
    //    Actor::SetPosition を直接叩く移動（MoveComponent を経由しない）
    //    にも対応できるよう、実位置の差分で判定する。
    //=============================================================
    void UpdateMovementTracking();
    bool IsActorMoving(const Actor* actor) const;
    void ApplyRule(const CollisionRule& rule);
    CollisionRules mRules = CollisionRules::Defaults();
    ColliderRegistry mRegistry;
    TerrainCollision mTerrain;
    PhysicsStats mStats;
    GroundQueries mGround{mRegistry, mTerrain, mStats};
    PhysicsQueries mQueries{mRegistry, mStats};

    std::unordered_map<const Actor*, Vector3> mLastActorPositions;
    std::unordered_map<const Actor*, bool>    mIsMovingThisFrame;
};
} // namespace toy
