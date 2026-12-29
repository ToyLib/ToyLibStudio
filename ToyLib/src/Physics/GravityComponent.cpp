//======================================================================
// GravityComponent.cpp
//======================================================================
#include "Physics/GravityComponent.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/PhysWorld.h"

namespace toy {

//------------------------------------------------------------------------------
// ヘルパー：Actor の位置を更新し、BV / OBB / AABB を同期
//------------------------------------------------------------------------------
inline void SetOwnerPosAndSync(Actor* owner, const Vector3& pos)
{
    owner->SetPosition(pos);
    owner->ComputeWorldTransform();
}

//------------------------------------------------------------------------------
// ctor
//------------------------------------------------------------------------------
GravityComponent::GravityComponent(Actor* a)
    : Component(a)
{
}

//------------------------------------------------------------------------------
// Update
// ・deltaTime をサブステップに分割して安定した重力・接地判定を行う
//------------------------------------------------------------------------------
void GravityComponent::OnUpdate(float dt)
{
    ColliderComponent* foot = FindFootCollider();
    if (!foot)
    {
        return;
    }

    // 自己フラグが未設定なら FOOT として扱う
    if (mSelfFlag == 0)
    {
        mSelfFlag = C_FOOT;
    }

    if (IsAltitudeControlled())
    {
        // 水平移動直後の足位置を最初のサブステップから使う。
        GetOwner()->ComputeWorldTransform();
    }
    float remaining = dt;
    const float kMaxStep = 1.0f / 120.0f;

    while (remaining > 0.0f)
    {
        float step = std::min(remaining, kMaxStep);

        StepGravityOnce(step, foot);
        ApplyCeilingClamp(GetOwner());

        remaining -= step;
    }
}

bool GravityComponent::BeginAltitudeControl(float height, float riseSpeed, float fallSpeed)
{
    if (!mIsGrounded || !IsTickEnabled() || !(height > 0 && riseSpeed > 0 && fallSpeed > 0) ||
        !std::isfinite(height + riseSpeed + fallSpeed))
    {
        return false;
    }
    mAltitude = height;
    mRiseSpeed = riseSpeed;
    mDescentSpeed = fallSpeed;
    mIsGrounded = false;
    mGroundPose.grounded = false;
    mGroundCollider = {};
    mVelocityY = 0;
    return true;
}

void GravityComponent::BeginLanding()
{
    mAltitude = 0;
    mAtAltitude = false;
}

void GravityComponent::StopAltitudeControl()
{
    if (IsAltitudeControlled())
    {
        BeginLanding();
        mRiseSpeed = 0;
        mVelocityY = 0;
    }
}

// 足の真下で候補を探し、着地位置で通常と同じ支持点数を要求する。
static bool LandingSurface(const GroundQueries& ground, ColliderComponent* foot,
                           Vector3 point, float bottom, GroundHit& hit)
{
    const ColliderFilter filter{.allOf = C_GROUND, .noneOf = C_BODY};
    point.y = bottom + .01f;
    if (!ground.RayDown(point, 1000.f, filter, hit) || !ground.IsWalkable(hit))
    {
        return false;
    }
    auto offset = point - foot->GetBoundingVolume()->GetOBB()->pos;
    offset.y = hit.y - bottom;
    GroundHit support;
    return ground.SampleFoot(foot, filter, support, offset) && std::abs(support.y - hit.y) < .01f;
}

Vector3 GravityComponent::LimitTerrainMove(Actor& actor, const Vector3& goal)
{
    const auto start = actor.GetPosition();
    const Vector3 delta(goal.x - start.x, 0, goal.z - start.z);
    if (delta.LengthSq() < 1.e-10f)
    {
        return goal;
    }
    auto* gravity = actor.GetComponent<GravityComponent>();
    if (!gravity || !gravity->IsTickEnabled())
    {
        return goal;
    }
    const auto* phys = actor.GetApp()->GetPhysWorld();
    const auto& terrain = phys->Terrain();
    if (!terrain.PolygonCount() && !gravity->IsAltitudeControlled())
    {
        return goal;
    }
    auto* foot = gravity->FindFootCollider();
    const auto box = foot ? foot->GetBoundingVolume()->GetOBB() : nullptr;
    if (!box)
    {
        return goal;
    }

    // 足元より低い面は飛び越し・下りを許可する。上層の床は拾わない。
    const float bottom = GetOBBMinY(*box);
    const float top = 2.f * box->pos.y - bottom;
    const float lift = 2.f * (gravity->mMaxStepUp + gravity->mPenetrationEps);
    constexpr float kSampleDistance = .15f;
    const int count = std::max(1, static_cast<int>(std::ceil(delta.Length() / kSampleDistance)));
    Vector3 result = goal;
    for (int i = 1; i <= count; ++i)
    {
        const auto point = box->pos + delta * (static_cast<float>(i) / count);
        GroundHit hit;
        if (gravity->IsAltitudeControlled() && !LandingSurface(phys->Ground(), foot, point, bottom, hit))
        {
            return start + delta * (static_cast<float>(i - 1) / count);
        }
        if (terrain.Below(point, top, hit) && hit.y > bottom &&
            (hit.y > bottom + lift || (!phys->Ground().IsWalkable(hit) && Vector3::Dot(hit.normal, delta) < 0.f)))
        {
            result = start + delta * (static_cast<float>(i - 1) / count);
            break;
        }
    }
    result.y = goal.y;
    return result;
}

float GravityComponent::GetOBBMinY(const OBB& obb)
{
    const float dy =
        std::fabs(obb.axisX.y) * obb.radius.x +
        std::fabs(obb.axisY.y) * obb.radius.y +
        std::fabs(obb.axisZ.y) * obb.radius.z;

    return obb.pos.y - dy;
}


//------------------------------------------------------------------------------
// StepGravityOnce
// ・サブステップ 1 回分の重力・接地・床追従処理
//------------------------------------------------------------------------------
void GravityComponent::StepGravityOnce(float deltaTime, ColliderComponent* foot)
{
    Actor* owner    = GetOwner();
    PhysWorld* phys = owner ? owner->GetApp()->GetPhysWorld() : nullptr;
    if (!owner || !phys || !foot)
    {
        return;
    }

    const bool wasGrounded = mIsGrounded;

    //==========================================================================
    // Pre) 動く床への追従（前フレームの接地床で“予測”追従）
    //==========================================================================
    if (mIsGrounded)
    {
        if (auto* ground = mGroundCollider.Resolve())
        {
            if (Actor* groundOwner = ground->GetOwner())
            {
                const Vector3 groundPos = groundOwner->GetPosition();
                const Vector3 deltaG    = groundPos - mPrevGroundPos;

                if (deltaG.LengthSq() > 1e-12f)
                {
                    Vector3 pos = owner->GetPosition();
                    pos += deltaG;
                    SetOwnerPosAndSync(owner, pos);
                }

                mPrevGroundPos = groundPos;
            }
        }
    }

    //==========================================================================
    // 0) 現在の足位置（OBB 最下点）
    //==========================================================================
    auto obbPtr = foot->GetBoundingVolume()->GetOBB();
    if (!obbPtr)
    {
        return;
    }

    const OBB& footObb = *obbPtr;

    const float footY0   = GetOBBMinY(footObb);
    const float offsetY0 = owner->GetPosition().y - footY0;

    // 足OBB下面中心（XZ基準点）
    mFootBottomPos = footObb.pos - footObb.axisY * footObb.radius.y;
    mHasFootBottom = true;

    //==========================================================================
    // 1) 真下の床を取得（5点サンプル）
    //==========================================================================
    GroundHit hit;
    if (IsAltitudeControlled())
    {
        if (LandingSurface(phys->Ground(), foot, footObb.pos, footY0, hit))
        {
            const float diff = hit.y + mAltitude - footY0;
            const float step = std::clamp(diff, -mDescentSpeed * deltaTime, mRiseSpeed * deltaTime);
            mVelocityY = step / deltaTime;
            SetOwnerPosAndSync(owner, owner->GetPosition() + Vector3::UnitY * step);
            mFootBottomPos.y += step;
            // 端数サブステップでも OBB の再計算による丸め誤差で到達を取り消さない。
            mAtAltitude = std::abs(diff - step) <= 1.e-4f;
            if (mAtAltitude && IsLanding())
            {
                StopAltitudeControl();
                mIsGrounded = true;
                TrackGround(hit);
            }
            UpdateGroundPoseCache(owner, hit, deltaTime, mIsGrounded, wasGrounded);
            return;
        }
        StopAltitudeControl();
    }
    const float maxLift = (mMaxStepUp + mPenetrationEps) * 2.f;
    bool hasGround = phys->Ground().SampleFoot(foot, {.allOf = C_GROUND}, hit);
    // 上層の急斜面で支持点が不足した場合も、補正可能な高さに絞って下層を探す。
    if (hasGround ? hit.y > footY0 + maxLift : phys->Terrain().PolygonCount() > 0)
    {
        hasGround = phys->Ground().SampleFoot(foot, {.allOf = C_GROUND}, hit,
                                              Vector3::Zero, footY0 + maxLift);
    }

    // 接地候補から除外された急斜面も、通り抜けられる空間ではない。
    // 足の中心が地表に触れると斜面を下り、歩ける面に戻るまではジャンプを許可しない。
    GroundHit surface;
    const bool centerSupported = hasGround && hit.pos.x == footObb.pos.x && hit.pos.z == footObb.pos.z;
    if (!centerSupported && mVelocityY <= 0.f &&
        phys->Terrain().Below(footObb.pos, footY0 + mMaxStepUp + mPenetrationEps, surface) &&
        (!hasGround || surface.y > hit.y) &&
        surface.y >= footY0 + std::max(mMaxFallSpeed, mVelocityY + mGravityAccel * deltaTime) * deltaTime)
    {
        // 中心一点の補正は接地判定に昇格させない。急斜面だけ下方へ滑らせる。
        Vector3 pos = owner->GetPosition();
        if (!phys->Ground().IsWalkable(surface))
        {
            Vector3 downhill(surface.normal.x, 0, surface.normal.z);
            downhill.Normalize();
            constexpr float kSlideSpeed = 4.f;
            const auto slide = downhill * (kSlideSpeed * deltaTime);
            GroundHit next;
            if (phys->Terrain().Below(footObb.pos + slide, surface.y + .01f, next) && next.y < surface.y)
            {
                pos += slide;
            }
        }
        pos.y = surface.y + offsetY0 + .001f;
        SetOwnerPosAndSync(owner, pos);
        mVelocityY = 0.f;
        mIsGrounded = false;
        mGroundCollider = {};
        mGroundPose = {};
        return;
    }

    // 法線の反転防止（フレーム間の安定化）
    if (hasGround)
    {
        if (Vector3::Dot(hit.normal, mPrevGroundNormal) < 0.0f)
        {
            hit.normal *= -1.0f;
        }
        mPrevGroundNormal = hit.normal;
    }

    //==========================================================================
    // 2) 地面姿勢キャッシュ更新（取得できたら常に更新）
    //==========================================================================
    if (hasGround)
    {
        UpdateGroundPoseCache(owner, hit, deltaTime, mIsGrounded, wasGrounded);
    }
    else
    {
        mGroundPose.valid    = false;
        mGroundPose.grounded = false;
        mGroundPose.collider = {};
    }

    //==========================================================================
    // 移動する床に追従するため、接地中は足元のコライダーを毎回確認する。
    //==========================================================================
    if (hasGround && mIsGrounded && mGroundCollider.Id() != hit.collider.Id())
    {
        TrackGround(hit);
    }

    //==========================================================================
    // 3) 接地中の貼り付き処理（重力を入れない）
    //==========================================================================
    // 貼り付き、押し上げ、通常着地、段差補正で同じ着地処理を使う。
    const auto land = [&] {
        Vector3 pos = owner->GetPosition();
        pos.y = hit.y + offsetY0 + 0.001f;
        SetOwnerPosAndSync(owner, pos);
        mVelocityY = 0.0f;
        mIsGrounded = true;
        TrackGround(hit);
        UpdateGroundPoseCache(owner, hit, deltaTime, true, wasGrounded);
        if (mEnableGroundPose)
        {
            owner->SetPoseRotation(mGroundPose.smooth);
        }
    };

    if (mIsGrounded && hasGround)
    {
        const float groundY = hit.y;
        const float gap     = footY0 - groundY;

        const float kStickUp   = 0.03f;
        const float kStickDown = mPenetrationEps + 0.02f;

        // (A) 通常の貼り付き
        if (gap <= kStickUp && gap >= -kStickDown)
        {
            land();
            return;
        }

        // (B) 動く床が上昇した場合の押し上げ
        if (gap < -kStickDown)
        {
            const float lift    = -gap;
            const float kLiftUp = (mMaxStepUp + mPenetrationEps) + 0.02f;

            if (lift <= kLiftUp)
            {
                land();
                return;
            }
        }
    }

    //==========================================================================
    // 4) 空中：重力加速
    //==========================================================================
    mVelocityY += mGravityAccel * deltaTime;
    if (mVelocityY < mMaxFallSpeed)
    {
        mVelocityY = mMaxFallSpeed;
    }

    const float nextFootY = footY0 + mVelocityY * deltaTime;

    //==========================================================================
    // 5) 落下中の着地スナップ判定
    //==========================================================================
    if (hasGround && mVelocityY <= 0.0f)
    {
        const float groundY = hit.y;

        const float upLimit    = mMaxStepUp   + mPenetrationEps;
        const float downLimit  = mMaxStepDown + mPenetrationEps;

        const bool  withinUp   = (groundY <= footY0 + upLimit);
        const float yGapNext   = groundY - nextFootY;
        const bool  withinDown = (yGapNext >= -downLimit);

        if (withinUp && withinDown)
        {
            land();
            return;
        }
    }
    
    //==========================================================================
    // 5.5) Safety: hasGround なのにスナップ条件に入れなかった場合の救済
    //   - OBBが天井/壁と絡むと withinUp/withinDown が一瞬外れて「自由落下」に落ちやすい
    //   - 「床っぽい法線」かつ「近い」なら床に寄せて確定させる
    //==========================================================================
    if (hasGround && mVelocityY <= 0.0f)
    {
        // 地面の法線と上方向の内積で傾斜を判定する。0.5 は約 60 度に相当する。
        constexpr float kCosFloorLike = 0.5f;

        if (hit.normal.y >= kCosFloorLike)
        {
            const float groundY = hit.y;

            // 通常判定より少し広めに救済する
            const float upLimit2   = maxLift;
            const float downLimit2 = (mMaxStepDown + mPenetrationEps) * 2.0f;

            const bool  withinUp2   = (groundY <= footY0 + upLimit2);
            const float yGapNext2   = groundY - nextFootY;
            const bool  withinDown2 = (yGapNext2 >= -downLimit2);

            if (withinUp2 && withinDown2)
            {
                // ここは「床を信じて確定」
                land();
                return;
            }
        }
    }

    //==========================================================================
    // 6) 自由落下
    //==========================================================================
    mIsGrounded     = false;
    mGroundCollider = {};

    mGroundPose.valid    = hasGround;
    mGroundPose.grounded = false;

    Vector3 pos = owner->GetPosition();
    pos.y += mVelocityY * deltaTime;
    SetOwnerPosAndSync(owner, pos);
}

//------------------------------------------------------------------------------
// 天井衝突処理（上昇中のみ）
//------------------------------------------------------------------------------
void GravityComponent::ApplyCeilingClamp(Actor* owner)
{
    if (!owner || mVelocityY <= 0.0f)
    {
        return;
    }

    PhysWorld* phys = owner->GetApp()->GetPhysWorld();
    if (!phys)
    {
        return;
    }

    Vector3 push = Vector3::Zero;

    if (phys->ResolveCeiling(owner, IsAltitudeControlled() ? mSelfFlag | C_BODY : mSelfFlag, C_CEILING, push))
    {
        if (IsAltitudeControlled())
        {
            BeginLanding();
            mFootBottomPos.y += push.y;
        }
        owner->SetPosition(owner->GetPosition() + push);
        owner->ComputeWorldTransform();
        mVelocityY = 0.0f;
    }
}

//------------------------------------------------------------------------------
// 地面姿勢キャッシュ更新
//------------------------------------------------------------------------------
void GravityComponent::UpdateGroundPoseCache(Actor* owner,
                                             const GroundHit& hit,
                                             float deltaTime,
                                             bool groundedNow,
                                             bool wasGrounded)
{
    if (!owner)
    {
        return;
    }

    mGroundPose.valid    = true;
    mGroundPose.grounded = groundedNow;
    mGroundPose.y        = hit.y;
    mGroundPose.normal   = hit.normal;
    mGroundPose.collider = hit.collider;

    Quaternion inv = owner->GetRotation();
    inv.Conjugate();

    Vector3 localNormal = Vector3::Transform(hit.normal, inv);
    if (localNormal.LengthSq() < Math::NearZeroEpsilon)
    {
        mGroundPose.raw = Quaternion::Identity;
        return;
    }
    localNormal.Normalize();

    const Vector3 localUp = Vector3::UnitY;
    float dot = Math::Clamp(Vector3::Dot(localUp, localNormal), -1.0f, 1.0f);
    const float angle = Math::Acos(dot);

    Quaternion target = Quaternion::Identity;
    if (angle >= 0.001f)
    {
        Vector3 axis = Vector3::Cross(localUp, localNormal);
        if (axis.LengthSq() > Math::NearZeroEpsilon)
        {
            axis.Normalize();
            target = Quaternion(axis, angle);
        }
    }

    mGroundPose.raw = target;

    const float poseLerpSpeed = 12.0f;
    const float t = Math::Clamp(deltaTime * poseLerpSpeed, 0.0f, 1.0f);

    if (!wasGrounded && groundedNow)
    {
        mGroundPose.smooth = target;
    }
    else
    {
        mGroundPose.smooth = Quaternion::Slerp(mGroundPose.smooth, target, t);
    }
}

//------------------------------------------------------------------------------
// C_FOOT Collider 探索
//------------------------------------------------------------------------------
void GravityComponent::TrackGround(const GroundHit& hit)
{
    mGroundCollider = hit.collider;
    if (auto* c = mGroundCollider.Resolve())
    {
        mPrevGroundPos = c->GetOwner()->GetPosition();
    }
}

ColliderComponent* GravityComponent::FindFootCollider()
{
    for (auto* comp : GetOwner()->GetAllComponents<ColliderComponent>())
    {
        if (comp->HasFlag(C_FOOT))
        {
            return comp;
        }
    }
    return nullptr;
}

//------------------------------------------------------------------------------
// Jump
// ・接地中のみジャンプ可能
// ・上向き初速を与えて空中状態に移行する
//------------------------------------------------------------------------------
void GravityComponent::Jump()
{
    if (!mIsGrounded)
    {
        return;
    }

    mVelocityY  = mJumpSpeed;
    mIsGrounded = false;

    // 接地フラグだけ落とす。
    // 真下に地面があれば GroundPose は引き続き更新される。
    mGroundPose.grounded = false;
}

} // namespace toy
