#pragma once

#include "KitCharacter/Character.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace toy::kit::runtime {

// 座標の Y は足元の支持面。Actor を仮移動せず、現在の足裏と胴体で調べる。
class GroundPath
{
public:
    explicit GroundPath(const Character& body)
        : mActor(body.GetActorHandle().Resolve()), mGravity(body.Gravity())
    {
        const auto* collider = body.GetBodyCollider();
        if (!mActor || !mGravity || !collider)
        {
            return;
        }
        const auto box = collider->GetBoundingVolume()->GetOBB();
        if (!box)
        {
            return;
        }
        mRadius = std::max(box->radius.x, box->radius.z);
        mHeight = box->radius.y;
        for (const auto* part : mActor->GetAllComponents<ColliderComponent>())
        {
            if (part->HasFlag(C_FOOT))
            {
                mFoot = part;
                break;
            }
        }
    }

    static Vector3 Position(const Character& body)
    {
        auto point = body.GetPosition();
        if (body.Gravity() && body.Gravity()->HasGroundPose())
        {
            point.y = body.Gravity()->GetGroundY();
        }
        return point;
    }

    float Radius() const { return mRadius; }

    // 途中の支持面を順に追い、下り坂と崖、上下に重なる床を区別する。
    bool Trace(Vector3 from, Vector3& to) const
    {
        if (!mFoot || !mGravity->HasGroundPose())
        {
            return false;
        }
        const auto* phys = mActor->GetApp()->GetPhysWorld();
        const auto& ground = phys->Ground();
        const auto delta = Vector3(to.x - from.x, 0, to.z - from.z);
        const float length = delta.Length();
        if (length < .001f)
        {
            to.y = from.y;
            return true;
        }
        const auto dir = delta * (1.f / length);
        const auto side = Vector3(-dir.z, 0, dir.x);
        const auto origin = mActor->GetPosition();
        constexpr float kSpacing = .25f;
        const int steps = static_cast<int>(std::ceil(length / kSpacing));
        const ColliderFilter floor{.allOf = C_GROUND, .noneOf = C_BODY};
        const ColliderFilter walls{.allOf = C_WALL, .noneOf = C_BODY};
        auto last = from;
        for (int i = 1; i <= steps; ++i)
        {
            auto point = from + delta * (static_cast<float>(i) / steps);
            Vector3 offset(point.x - origin.x, last.y - mGravity->GetGroundY(), point.z - origin.z);
            GroundHit hit;
            if (!ground.SampleFoot(mFoot, floor, hit, offset) || !ground.IsWalkable(hit) ||
                hit.y - last.y > mGravity->GetMaxStepUp() || last.y - hit.y > mGravity->GetMaxStepDown())
            {
                return false;
            }
            point.y = hit.y;
            last = point;
        }
        // 体幅の中央・左右を低い障害物と胴体の高さで照会する。
        for (float height : {mGravity->GetMaxStepUp() + .05f, mHeight})
        {
            for (float width : {-mRadius, 0.f, mRadius})
            {
                const auto shift = side * width + Vector3(0, height, 0);
                Vector3 pos, normal;
                if (phys->Queries().CastWall(from + shift, last + shift + dir * mRadius,
                                              walls, mActor, .707f, pos, normal))
                {
                    return false;
                }
            }
        }
        to.y = last.y;
        return true;
    }

    bool Connects(const Vector3& from, Vector3 goal) const
    {
        const float expected = goal.y;
        return Trace(from, goal) && std::abs(goal.y - expected) <= mGravity->GetMaxStepUp();
    }

private:
    const Actor* mActor{};
    const GravityComponent* mGravity{};
    const ColliderComponent* mFoot{};
    float mRadius{};
    float mHeight{};
};

} // namespace toy::kit::runtime
