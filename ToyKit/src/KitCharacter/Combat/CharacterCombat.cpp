#include "KitCharacter/Combat/CharacterCombat.h"
#include "KitCharacter/Character.h"
#include "KitGameplay/MovementUtil.h"

#include <algorithm>

namespace toy::kit::detail {

void CharacterCombat::StartHitStop(float duration)
{
    // 同時に複数体へ命中しても停止時間は加算しない。
    mHitStopRemaining = std::max(mHitStopRemaining, duration);
}

// 停止終了フレームは、停止時間を超えた分だけ移動と索敵を進める。
float CharacterCombat::ConsumeHitStop(float dt)
{
    const float consumed = std::min(dt, mHitStopRemaining);
    mHitStopRemaining -= consumed;
    return dt - consumed;
}

void CharacterCombat::StartKnockback(Vector3 direction, float distance, float duration)
{
    direction.y = 0.0f;
    if (direction.LengthSq() < Math::NearZeroEpsilon || distance <= 0.0f || duration <= 0.0f)
    {
        return;
    }
    direction.Normalize();
    // 攻撃中の踏み込みや元の位置への復帰で押し出しを打ち消さない。
    mApproachOffset = Vector3::Zero;
    mKnockbackOffset = direction * distance;
    mKnockbackDuration = duration;
    mKnockbackRemaining = duration;
}

Vector3 CharacterCombat::AdvanceKnockback(float deltaTime)
{
    if (mKnockbackRemaining <= 0.0f || deltaTime <= 0.0f)
    {
        return Vector3::Zero;
    }

    // 残り時間の二乗の差で減速させ、接地補正後の現在位置に加算する。
    const float before = mKnockbackRemaining / mKnockbackDuration;
    mKnockbackRemaining = std::max(0.0f, mKnockbackRemaining - deltaTime);
    const float after = mKnockbackRemaining / mKnockbackDuration;
    return mKnockbackOffset * (before * before - after * after);
}

void CharacterCombat::BeginAttack(Character& body, int clip, AttackTiming timing,
                                  const toy::ColliderComponent* collider)
{
    ++mAttackId;
    mAttackClip = clip;
    mAttackTiming = timing;
    mAttackActiveEmitted = false;
    body.SetAttackColliderActive(false);
    mApproachOffset = Vector3::Zero;
    mLastAttackProgress = 0.0f;
    if (!collider || body.mHitboxes.empty())
    {
        return;
    }

    const Vector3 target = collider->GetOwner()->GetPosition();
    // Agent は踏み込みのない攻撃でも、直前の移動方向から攻撃対象へ旋回する。
    if (body.GetAgentMove() || mAttackTiming.maxApproach > 0.f)
    {
        FaceTowardPointXZ(body, target);
    }
    if (mAttackTiming.maxApproach <= 0.f)
    {
        return;
    }
    mAttackOrigin = body.GetPosition();
    const Vector3 direction = DirectionTowardPointXZ(body, target);

    const float range = std::min(body.MeleeReach(collider), std::max(0.0f, mAttackTiming.attackRange));
    const float distance = GetDistanceXZ(body, target);
    mApproachOffset = direction * std::clamp(distance - range, 0.0f, mAttackTiming.maxApproach);
}

void CharacterCombat::UpdateAttackMovement(Character& body, float progress)
{
    if (mApproachOffset.LengthSq() == 0.0f || progress <= mLastAttackProgress)
    {
        return;
    }

    const float previous = mLastAttackProgress;
    mLastAttackProgress = progress;
    const float start = mAttackTiming.hitStart;
    const float end = mAttackTiming.hitEnd;

    // 入力時に決めた地点へ進む。壁に当たったら、その場で踏み込みを終了する。
    if (previous < start)
    {
        const float fraction = (std::min(progress, start) - previous) / (start - previous);
        const Vector3 step = (mAttackOrigin + mApproachOffset - body.GetPosition()) * fraction;
        if (!body.MoveUntilWall(step))
        {
            mApproachOffset = body.GetPosition() - mAttackOrigin;
            mApproachOffset.y = 0.0f;
        }
    }

    if (progress <= end)
    {
        return;
    }
    const float from = std::max(previous, end);
    const float remaining = (1.0f - progress) / (1.0f - from);
    const float ratio = std::clamp(mAttackTiming.returnRatio, 0.0f, 1.0f);
    const Vector3 destination = mAttackOrigin + mApproachOffset * (1.0f - ratio);
    if (!body.MoveUntilWall((destination - body.GetPosition()) * (1.0f - remaining * remaining)))
    {
        mApproachOffset = Vector3::Zero;
    }
}

void CharacterCombat::CancelAttack(Character& body)
{
    mAttackClip = -1;
    body.SetAttackColliderActive(false);
}

void CharacterCombat::UpdateAttack(Character& body)
{
    if (!IsAttacking())
    {
        return;
    }
    const auto* anim = body.mMesh->Animation();
    if (body.mMovable || anim->CurrentClip() != mAttackClip || anim->IsLooping() || anim->IsFinished())
    {
        // PlayOnce は最終フレームで待機クリップへ戻り、進捗が0にリセットされる。
        if (!body.mMovable && (anim->IsLooping() || anim->IsFinished()) && mLastAttackProgress >= mAttackTiming.hitEnd)
        {
            UpdateAttackMovement(body, 1.0f);
        }
        CancelAttack(body);
    }
    else
    {
        const float progress = anim->GetNormalizedTime();
        UpdateAttackMovement(body, progress);
        if (mAttackTiming.useHitbox)
        {
            body.UpdateHitboxes(mAttackClip, progress, progress >= mAttackTiming.hitStart && progress < mAttackTiming.hitEnd);
        }
        // 近接判定を使わない攻撃でも、発射などの処理を開始できるように一度だけ通知する。
        if (!mAttackActiveEmitted && progress >= mAttackTiming.hitStart)
        {
            mAttackActiveEmitted = true;
            body.OnAttackActive().Emit(AttackActiveEvent{ mAttackClip });
        }
    }
}

} // namespace toy::kit::detail
