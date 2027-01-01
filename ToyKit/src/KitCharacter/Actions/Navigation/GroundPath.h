#pragma once

#include "KitCharacter/Character.h"
#include "KitGameplay/MovementUtil.h"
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

    bool HasWidth(const Vector3& center, const Vector3& right, float halfWidth) const
    {
        const auto middle = center + Vector3(0, mHeight, 0);
        const auto span = right * halfWidth;
        Vector3 pos, normal;
        const auto& queries = mActor->GetApp()->GetPhysWorld()->Queries();
        const ColliderFilter walls{.allOf = C_WALL, .noneOf = C_BODY};
        return !queries.CastWall(middle, middle + span, walls, mActor, .707f, pos, normal) &&
               !queries.CastWall(middle, middle - span, walls, mActor, .707f, pos, normal);
    }

    // 通路では同じ陣営の地上の仲間にだけ間隔を空ける。経路の障害物には含めない。
    bool WaitingBehind(const Prefab& leader, const Vector3& direction, float step) const
    {
        const auto* world = mActor->GetApp()->GetPhysWorld();
        const auto start = mActor->GetPosition();
        const auto* target = leader.GetBodyCollider();
        const auto allies = world->Queries().OverlapSphere(start + Vector3(0, mHeight, 0), mRadius + step + .5f,
            {.allOf = C_PLAYER_TEAM | C_BODY | C_WALL});
        for (const auto& handle : allies)
        {
            const auto* other = handle.Resolve();
            if (!other || other == target || other->GetOwner() == mActor)
            {
                continue;
            }
            const auto box = other->GetBoundingVolume()->GetOBB();
            if (!box)
            {
                continue;
            }
            const auto delta = other->GetOwner()->GetPosition() - start;
            const float ahead = Vector3::Dot(delta, direction);
            const float lateral = std::abs(delta.x * direction.z - delta.z * direction.x);
            const float gap = mRadius + std::max(box->radius.x, box->radius.z) + .25f;
            if (ahead > .1f && ahead < gap + step && lateral < gap * .75f &&
                GetDistanceXZ(leader, other->GetOwner()->GetPosition()) < GetDistanceXZ(leader, start))
            {
                return true;
            }
        }
        return false;
    }

    // 途中の支持面を順に追い、下り坂と崖、上下に重なる床を区別する。
    bool Trace(Vector3 from, Vector3& to, bool approach = false) const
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
        if (length > 80.f)
        {
            return false;
        }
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
                // リーダーの足元まで胴体を運ぶ必要はない。壁際の合流でも中心線は最後まで調べる。
                auto end = last + dir * mRadius;
                if (approach)
                {
                    if (width != 0 && length <= mRadius)
                    {
                        continue;
                    }
                    end = width == 0 ? last : last - dir * mRadius;
                }
                if (phys->Queries().CastWall(from + shift, end + shift,
                                              walls, mActor, .707f, pos, normal))
                {
                    return false;
                }
            }
        }
        to.y = last.y;
        return true;
    }

    bool Connects(const Vector3& from, Vector3 goal, bool approach = false) const
    {
        const float expected = goal.y;
        return Trace(from, goal, approach) && std::abs(goal.y - expected) <= mGravity->GetMaxStepUp();
    }

private:
    const Actor* mActor{};
    const GravityComponent* mGravity{};
    const ColliderComponent* mFoot{};
    float mRadius{};
    float mHeight{};
};

} // namespace toy::kit::runtime
