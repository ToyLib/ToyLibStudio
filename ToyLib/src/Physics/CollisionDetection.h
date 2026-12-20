#pragma once
#include "Utils/MathUtil.h"

namespace toy {
class ColliderComponent;
struct OBB;

// コライダーの組から接触を検出し、衝突を解決するための情報を求める。
class CollisionDetection
{
public:
    bool JudgeWithRadius(const ColliderComponent* col1,
                         const ColliderComponent* col2) const;

    bool JudgeWithOBB(const ColliderComponent* col1,
                      const ColliderComponent* col2) const;

    bool CompareLengthOBB(const struct OBB* cA,
                          const struct OBB* cB,
                          const Vector3& vSep,
                          const Vector3& vDistance) const;

    bool IsCollideBoxOBB(const OBB* cA, const OBB* cB) const;

    //-------------------------------------------------------------------------
    // MTV
    //-------------------------------------------------------------------------
    struct MTVResult
    {
        bool    valid { false };
        float   depth { Math::Infinity };
        Vector3 axis  { Vector3::Zero }; // normalized
    };

    bool CompareLengthOBB_MTV(const struct OBB* cA,
                              const struct OBB* cB,
                              const Vector3& vSep,
                              const Vector3& vDistance,
                              MTVResult& mtv) const;

    bool IsCollideBoxOBB_MTV(const struct OBB* cA,
                             const struct OBB* cB,
                             MTVResult& mtv) const;
    struct Contact
    {
        bool hit { false };

        float   depth  { 0.0f };
        Vector3 normal { Vector3::UnitY }; // direction to push A
        Vector3 mtv    { Vector3::Zero };  // normal * (depth + eps)
    };

    bool IntersectOBBContact(const OBB* a, const OBB* b, Contact& out) const;
    Vector3 ComputePushBackDirection(const ColliderComponent* a,
                                     const ColliderComponent* b,
                                     bool allowY) const;
};

// 検出した接触情報に基づき、衝突した物体の位置を補正する。
class CollisionResolver
{
public:
    void Consider(const ColliderComponent& a, const ColliderComponent& b, bool allowY);
    bool Apply(class Actor& actor) const;
private:
    Vector3 mPush = Vector3::Zero;
    float mLengthSq = 1e-10f;
};
} // namespace toy
