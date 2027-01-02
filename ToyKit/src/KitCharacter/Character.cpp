#include "KitCharacter/Motion/MotionController.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitGameplay/Projectile/Projectile.h"
#include "KitGameplay/MovementUtil.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Physics/ColliderComponent.h"
#include "Physics/PhysWorld.h"
#include "Physics/GravityComponent.h"
#include "Movement/AgentMoveComponent.h"
#include "Movement/DirMoveComponent.h"
#include "Movement/OrbitMoveComponent.h"
#include "Camera/OrbitCameraComponent.h"
#include "Camera/FollowCameraComponent.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace toy::kit {

//-----------------------------------------------------------------------------
Character::Character(toy::Application* app, const CharacterCreateInfo& desc)
    : Prefab(app)
    , mDesc(desc)
{
    if (desc.enableLockOnCombat && desc.control != CharacterCreateInfo::Control::Player)
    {
        throw std::invalid_argument("Lock-on requires player control");
    }
    if (desc.control == CharacterCreateInfo::Control::Agent)
    {
        if (!std::isfinite(desc.turnSpeedDegPerSec) || desc.turnSpeedDegPerSec < 0.f)
        {
            throw std::invalid_argument("Invalid turnSpeedDegPerSec");
        }
        mAgentMove = GetActor()->CreateComponent<toy::AgentMoveComponent>();
    }
    SetupMesh(desc);
    SetupCollider(desc);

    SetupCombatBoxes(desc);
    OnCollision().Connect([this](const CollisionEvent& event)
    {
        if (event.self && event.self->HasFlag(toy::C_HURTBOX))
        {
            HandleCollision(event);
        }
    });

    SetupGravity(desc);

    if (desc.control == CharacterCreateInfo::Control::Player)
    {
        SetupMove();
        SetupCamera(desc);
    }

    if (desc.enableVision || desc.enableLockOnCombat)
    {
        SetupSensor(desc.visionFovDeg, desc.visionMaxDist, desc.visionFilter,
                    desc.visionRequireLOS, desc.visionNearDist);
    }

    if (desc.enableLockOnCombat)
    {
        mLockOn.emplace(*this, desc, [this](const toy::ColliderComponent& col) -> std::optional<float> {
            const auto pos = GetApp()->GetRenderer()->WorldToScreen(col.GetCenterPosition()).virtualScreen;
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y))
            {
                return {};
            }
            if (std::fabs(pos.x) < 1e-4f && std::fabs(pos.y) < 1e-4f)
            {
                return {};
            }
            return pos.x;
        });
        mOrbitMove->SetCenterResolver([self = GetTargetHandle()]() -> toy::Actor* {
            const auto* owner = static_cast<const Character*>(self.Resolve());
            const auto* target = owner ? owner->GetLockedTarget() : nullptr;
            return target ? target->GetOwner() : nullptr;
        });
    }

    SetupPresentation(desc);
}

//=============================================================================
// キャラクターの操作
//=============================================================================
void Character::SetVisible(bool visible)
{
    mVisible = visible;
    mOnVisibilityChanged.Emit(visible);
    if (mMesh)
    {
        mMesh->SetVisible(visible);
    }
}

void Character::SetCollisionEnabled(bool enabled)
{
    if (mCollider)
    {
        mCollider->SetEnabled(enabled);
        for (auto* part : mHurtboxes)
        {
            part->SetEnabled(enabled);
        }
        if (!enabled)
        {
            SetAttackColliderActive(false);
        }
    }
}

void Character::Jump()
{
    if (mGravity)
    {
        mGravity->Jump();
    }
}

bool Character::IsGrounded() const
{
    return mGravity && mGravity->IsGrounded();
}

float Character::GetVerticalVelocity() const
{
    return mGravity ? mGravity->GetVelocityY() : 0.0f;
}

bool Character::WalkToward(const Vector3& destination, float speed, float dt)
{
    constexpr float tolerance = .05f;
    const float distance = GetDistanceXZ(*this, destination);
    if (distance <= tolerance)
    {
        return true;
    }
    if (!IsMovable() || !mCollider || !(dt > 0 && speed > 0))
    {
        return false;
    }
    FaceTowardPointXZ(*this, destination);
    MoveUntilWall(DirectionTowardPointXZ(*this, destination) * std::min(distance, speed * dt));
    return GetDistanceXZ(*this, destination) <= tolerance;
}

bool Character::IsMoving() const
{
    return mActiveMove &&
           (mActiveMove->GetForwardSpeed() != 0.0f ||
            mActiveMove->GetRightSpeed()   != 0.0f ||
            mActiveMove->GetAngularSpeed() != 0.0f);
}

std::optional<Vector3> Character::FindMarkerWorldPosition(const std::string& id) const
{
    for (const auto& marker : mDesc.markers)
    {
        if (marker.id != id)
        {
            continue;
        }
        const auto& p = marker.position;
        return LocalToWorldPoint(Vector3(p[0], p[1], p[2]));
    }
    return std::nullopt;
}

void Character::UpdatePausedIdle(float dt)
{
    if (IsActive() && !GetActor()->GetUpdateWhilePaused())
    {
        if (mDialogueMotionEnabled)
        {
            if (auto* player = mMesh ? mMesh->Animation() : nullptr; player && !player->IsPaused())
            {
                player->Update(dt);
            }
            return;
        }
        MotionController(mMesh).TickDialogueIdle(mDesc.idleClip, dt);
    }
}

void Character::PlayAnimation(int clipIndex, toy::AnimFlags flags)
{
    MotionController(mMesh).Loop(clipIndex, 0.f, flags);
}

void Character::CrossFadeAnimation(int clipIndex, float blendDuration, toy::AnimFlags flags)
{
    MotionController(mMesh).Loop(clipIndex, blendDuration, flags);
}

void Character::SetTrailStyle(const toy::TrailStyle& style)
{
    if (mMesh)
    {
        mMesh->SetTrailStyle(style);
    }
}

void Character::PlayAnimationOnce(int clipIndex, toy::OnceOptions options, toy::AnimFlags flags)
{
    MotionController(mMesh).Once(clipIndex, options, flags);
}

void Character::PlayAnimationOnce(int clipIndex, int returnClipIndex, toy::AnimFlags flags)
{
    PlayAnimationOnce(clipIndex, toy::OnceOptions{.next = returnClipIndex}, flags);
}

void Character::PlayAnimationOnce(int clipIndex, toy::AnimFlags flags)
{
    PlayAnimationOnce(clipIndex, toy::OnceOptions{}, flags);
}

const toy::AnimationPlayer* Character::MotionPlayer() const
{
    return mMesh ? mMesh->Animation() : nullptr;
}

bool Character::IsPlayingAnimationOnce() const
{
    const auto* player = MotionPlayer();
    return player && player->IsPlayingOnce();
}

void Character::SetAnimationSpeed(float rate)
{
    if (auto* anim = mMesh ? mMesh->Animation() : nullptr)
    {
        anim->SetSpeed(rate);
    }
}

void Character::BindStatus(CharacterStatusRules rules)
{
    mStatus = rules;
    mReceiveHit = {};
    if (rules.initialize)
    {
        rules.initialize(*this);
    }
    RefreshStatus();
}

void Character::RefreshStatus()
{
    mOnStatusChanged.Emit(GetStatus());
}

double Character::RestoreResource(const std::string& id, float amount)
{
    const auto it = mResources.find(id);
    if (it == mResources.end())
    {
        return 0;
    }
    auto resource = it->second.lock();
    if (!resource)
    {
        return 0;
    }
    const double before = resource->pool.Value();
    resource->pool.Restore(amount);
    return resource->pool.Value() - before;
}

std::optional<CharacterStatus> Character::GetStatus() const
{
    return mStatus.read ? mStatus.read(mDesc.parameters) : std::nullopt;
}

bool Character::IsDefeated() const
{
    const auto status = GetStatus();
    return status && status->defeated;
}

void Character::SetInt(const std::string& key, int value)
{
    mDesc.parameters.SetInt(key, value);
    if (mStatus.read)
    {
        RefreshStatus();
    }
}

void Character::SetHitReceiver(HitReceiver receiver)
{
    if (!receiver)
    {
        throw std::invalid_argument("Empty hit receiver");
    }
    mReceiveHit = std::move(receiver);
}

void Character::ReceiveHit(const IntParameters& hit)
{
    DispatchHit({nullptr, GetPosition(), hit}, Vector3::Zero);
}

std::vector<TargetHandle> Character::AreaTargets(Vector3 center, float radius, float height, bool allies) const
{
    std::vector<TargetHandle> result;
    if (!IsPlayerTeamBody() && !IsEnemyTeamBody())
    {
        return result;
    }
    const auto team = IsPlayerTeamBody() == allies ? C_PLAYER_TEAM : C_ENEMY_TEAM;
    const auto hits = GetApp()->GetPhysWorld()->Queries().OverlapSphere(center, std::hypot(radius, height),
        {.allOf = team | C_BODY});
    std::set<uint64_t> seen;
    for (const auto& handle : hits)
    {
        const auto* collider = handle.Resolve();
        auto* other = collider ? dynamic_cast<Character*>(FromActor(collider->GetOwner())) : nullptr;
        if (other && other->IsActive() && !other->IsDefeated() &&
            std::abs(other->GetPosition().y - center.y) <= height && GetDistanceXZ(*other, center) <= radius &&
            seen.insert(other->GetTargetHandle().InstanceId()).second)
        {
            result.push_back(other->GetTargetHandle());
        }
    }
    return result;
}

void Character::DealAreaHit(Character& target, Vector3 center, int damage)
{
    const auto direction = DirectionTowardPointXZ(target, center) * -1.f;
    const auto result = target.DispatchHit({GetActor(), center, {{"damage", damage}}}, direction, GetTargetHandle());
    if (result)
    {
        mOnAttackHit.Emit(AttackHitEvent{target.GetActor(), center, result->amount, result->remainingHp});
    }
}

bool Character::IsPlayerTeamBody() const
{
    const uint32_t flags = toy::C_PLAYER_TEAM | toy::C_BODY;
    return mCollider && mCollider->GetEnabled() && (mCollider->GetFlags() & flags) == flags;
}

bool Character::IsEnemyTeamBody() const
{
    const uint32_t flags = toy::C_ENEMY_TEAM | toy::C_BODY;
    return mCollider && mCollider->GetEnabled() && (mCollider->GetFlags() & flags) == flags;
}

std::optional<runtime::GuardProgress> Character::InspectGuard() const
{
    if (const auto state = mGuard.lock())
    {
        return *state;
    }
    return std::nullopt;
}

std::optional<DamageEvent> Character::DispatchHit(const AttackReceivedEvent& hit, const Vector3& hitDirection,
                                                  TargetHandle attacker, toy::Knockback knockback)
{
    if (!IsActive())
    {
        return std::nullopt;
    }
    // 通常攻撃は予備動作から終了まで、突進などは攻撃判定が出ている間を保護する。
    if (mDodgeProtected || IsInvulnerableDuringAttack())
    {
        return std::nullopt;
    }
    // 接触は維持し、命中ごとのコピーにだけ軽減を適用する。直接の ReceiveHit は方向不明。
    std::optional<AttackReceivedEvent> adjusted;
    if (auto guard = mGuard.lock(); guard && guard->ready && IsGrounded() && !IsDefeated())
    {
        const auto damage = hit.parameters.GetInt("damage").value_or(0);
        const float threshold = std::cos(Math::ToRadians(guard->angleDeg * .5f));
        if (damage > 0 && hitDirection.LengthSq() > Math::NearZeroEpsilon &&
            -Vector3::Dot(guard->forward, hitDirection) + 1.e-6f >= threshold)
        {
            const int reduced = guard->reduction == 1.f ? 0 :
                std::max(1, static_cast<int>(std::round(damage * (1.0 - guard->reduction))));
            adjusted = hit;
            adjusted->parameters.SetInt("damage", reduced);
            knockback.enabled = false;
            const GuardedEvent event{damage, reduced, hitDirection};
            if (guard->targetId && guard->targetId == attacker.InstanceId())
            {
                guard->blockedTarget = true;
            }
            guard->lastGuarded = event;
            mOnGuarded.Emit(event);
        }
    }
    const auto& received = adjusted ? *adjusted : hit;
    OnAttackReceived().Emit(received);
    if (!mReceiveHit || !IsActive() || IsDefeated())
    {
        return std::nullopt;
    }
    const auto before = GetStatus();
    mReceiveHit(*this, received.parameters);
    const auto after = GetStatus();
    if (!before || !after || after->hp >= before->hp)
    {
        return std::nullopt;
    }
    const int appliedDamage = before->hp - after->hp;
    if (knockback.enabled)
    {
        StartKnockback(hitDirection, knockback.distance, knockback.duration);
    }
    if (after->defeated && mLockOn)
    {
        mLockOn->Reset();
    }
    const DamageEvent result{appliedDamage, after->hp, hitDirection, attacker, adjusted.has_value()};
    mOnDamaged.Emit(result);
    return result;
}

void Character::StartHitStop(float duration)
{
    if (!mMesh || duration <= 0.0f)
    {
        return;
    }

    mCombat.StartHitStop(duration);
    mMesh->Animation()->Pause();
    if (mActiveMove)
    {
        mActiveMove->SetIsMovable(false);
    }
}

void Character::BeginDodge(const runtime::DodgeAction* owner)
{
    mDodgeOwner = owner;
    StopMovementInput();
}

void Character::StopMovementInput()
{
    if (mAgentMove)
    {
        mAgentMove->StopTurning();
    }
    // 通常移動とロックオン移動の残留入力を消す。被弾やノックバックの制御は維持する。
    if (mDirMove && mOrbitMove)
    {
        mDirMove->SetIsMovable(false);
        mOrbitMove->SetIsMovable(false);
    }
}

void Character::EndDodge(float cooldown)
{
    mDodgeProtected = false;
    mDodgeOwner = nullptr;
    mDodgeCooldown.Start(cooldown);
    RestoreMovementInput();
}

void Character::RestoreMovementInput()
{
    if (mDesc.control == CharacterCreateInfo::Control::Player)
    {
        UpdateMode();
    }
}

// 壁で移動を打ち切った場合は false。高さは重力と接地処理に任せる。
bool Character::MoveUntilWall(Vector3 step)
{
    step.y = 0.0f;
    if (step.LengthSq() < 1.0e-10f)
    {
        return true;
    }

    const auto box = mCollider->GetBoundingVolume()->GetWorldAABB();
    const Vector3 center = (box.min + box.max) * 0.5f;
    const Vector3 extent = (box.max - box.min) * 0.5f;
    Vector3 direction = step;
    direction.Normalize();
    const float radius = std::fabs(direction.x) * extent.x + std::fabs(direction.z) * extent.z;
    Vector3 hitPos, normal;
    const bool blocked = GetApp()->GetPhysWorld()->Queries().CastWall(center, center + step + direction * radius,
                                                     {.anyOf = toy::C_WALL}, GetActor(), 0.707f, hitPos, normal);
    if (blocked)
    {
        step = direction * std::max(0.0f, (hitPos - center).Length() - radius);
    }
    const auto goal = GetPosition() + step;
    if (!mAgentMove && mGravity)
    {
        SetPosition(toy::GravityComponent::LimitTerrainMove(*GetActor(), goal));
    }
    else
    {
        MoveByXZ(*this, step);
    }
    // エージェント側で地形に止められた場合も踏み込みや吹き飛ばしを打ち切る。
    return !blocked && (goal - GetPosition()).LengthSq() < Math::NearZeroEpsilon;
}

bool Character::PlayAttack(int clipIndex, int returnClipIndex, AttackTiming timing, toy::AnimFlags flags,
                          const toy::ColliderComponent* target)
{
    return PlayAttack(clipIndex, toy::OnceOptions{.next = returnClipIndex}, timing, flags, target);
}

bool Character::PlayAttack(int clipIndex, toy::OnceOptions options, AttackTiming timing, toy::AnimFlags flags,
                           const toy::ColliderComponent* target)
{
    if (!mMesh || !mMesh->GetMesh() || clipIndex < 0 ||
        static_cast<size_t>(clipIndex) >= mMesh->GetMesh()->GetAnimationClips().size())
    {
        return false;
    }

    PlayAnimationOnce(clipIndex, options, flags);
    const auto* anim = mMesh->Animation();
    if (!anim || anim->CurrentClip() != clipIndex || anim->IsLooping())
    {
        return false;
    }

    mMovable = false;
    mCombat.BeginAttack(*this, clipIndex, timing, target ? target : GetLockedTarget());
    return true;
}

float Character::MeleeReach(const toy::ColliderComponent* collider) const
{
    if (!collider || mHitboxes.empty())
    {
        return 0.0f;
    }
    const Vector3 target = collider->GetOwner()->GetPosition();
    const Vector3 direction = DirectionTowardPointXZ(*this, target);
    // 相手の手前側の面と攻撃判定の先端が少し重なる間合いまで詰める。
    const auto box = collider->GetBoundingVolume()->GetOBB();
    const float extent = std::fabs(Vector3::Dot(direction, box->axisX)) * box->radius.x
                       + std::fabs(Vector3::Dot(direction, box->axisZ)) * box->radius.z;
    const float nearSide = extent + Vector3::Dot(target - box->pos, direction);
    float reach{};
    for (size_t i = 0; i < mHitboxes.size(); ++i)
    {
        const auto* volume = mHitboxes[i]->GetBoundingVolume();
        const auto& part = mDesc.hitboxes[i];
        const auto bounds = volume->GetAABB();
        if (part.bone.empty())
        {
            reach = std::max(reach, bounds->max.z * GetScale());
            continue;
        }
        // 攻撃開始前の無効な OBB は更新されない。現在の骨格から水平面の最大半径を求める。
        Matrix4 world;
        if (!mMesh->BoneWorld(part.bone, world))
        {
            continue;
        }
        for (int corner = 0; corner < 8; ++corner)
        {
            const Vector3 point((corner & 1) ? bounds->max.x : bounds->min.x,
                                (corner & 2) ? bounds->max.y : bounds->min.y,
                                (corner & 4) ? bounds->max.z : bounds->min.z);
            reach = std::max(reach, GetDistanceXZ(*this, Vector3::Transform(point, world)));
        }
    }
    return std::max(0.0f, reach + nearSide - 0.1f);
}

void Character::StopAttacking()
{
    if (mLockOn)
    {
        mLockOn->Reset();
    }
    CancelAttack();
}

void Character::CancelAttack()
{
    mCombat.CancelAttack(*this);
}

bool Character::IsInvulnerableDuringAttack() const
{
    return (IsAttacking() || IsAttackColliderActive()) && mDesc.invulnerableDuringAttack;
}

bool Character::IsAttackColliderActive() const
{
    return std::any_of(mHitboxes.begin(), mHitboxes.end(), [](auto* box)
    {
        return box->GetEnabled();
    });
}

void Character::SetAttackColliderActive(bool active, std::optional<toy::Knockback> knockback)
{
    if (!active)
    {
        mHitTargets.clear();
        mActiveWindow = nullptr;
    }
    for (auto* box : mHitboxes)
    {
        box->SetKnockback(knockback.value_or(mDesc.knockback));
        box->SetEnabled(active && mCollider->GetEnabled());
    }
    if (mMesh && mDesc.invulnerableDuringAttack)
    {
        mMesh->SetGlowColor(IsInvulnerableDuringAttack() ? mDesc.invulnerableGlowColor : Vector3::Zero);
    }
}

void Character::UpdateHitboxes(int clip, float progress, bool active)
{
    bool custom{};
    for (const auto& window : mDesc.windows)
    {
        if (window.clip != clip)
        {
            continue;
        }
        custom = true;
        if (progress >= window.start && progress < window.end)
        {
            if (mActiveWindow != &window)
            {
                mHitTargets.clear();
                mActiveWindow = &window;
            }
            SetAttackColliderActive(true);
            for (size_t i = 0; i < mHitboxes.size(); ++i)
            {
                const auto& ids = window.hitboxes;
                if (std::find(ids.begin(), ids.end(), mDesc.hitboxes[i].id) == ids.end())
                {
                    mHitboxes[i]->SetEnabled(false);
                }
            }
            return;
        }
    }
    SetAttackColliderActive(!custom && active);
}

bool Character::TryLockOnTarget()
{
    return mLockOn && mLockOn->TryLock(mCombat.IsAttacking());
}

void Character::SelectNextTarget()
{
    if (mLockOn)
    {
        mLockOn->Select(LockOnController::Direction::Right, mCombat.IsAttacking());
    }
}

void Character::SelectPrevTarget()
{
    if (mLockOn)
    {
        mLockOn->Select(LockOnController::Direction::Left, mCombat.IsAttacking());
    }
}

void Character::ReleaseTarget()
{
    if (mLockOn)
    {
        mLockOn->Release();
    }
}

//=============================================================================
// セットアップ
//=============================================================================
void Character::SetupMesh(const CharacterCreateInfo& desc)
{
    mMesh = GetActor()->CreateComponent<toy::SkeletalMeshComponent>(desc.meshDrawOrder);

    const auto [meshMount, meshRelative] = GetApp()->GetAssetManager()->SplitPath(desc.model);
    auto mesh = GetApp()->GetAssetManager()->GetMesh(meshMount, meshRelative, desc.isRightHanded);
    mMesh->SetMesh(mesh);
    TrackLifecycleMesh(mMesh);
    if (auto* player = mMesh->Animation(); player && (!desc.motionTransitions.empty() || !desc.motionSpeeds.empty()))
    {
        player->Play(desc.idleClip);
        player->SetClipSpeeds(desc.motionSpeeds);
        player->SetTransitions(desc.motionTransitions);
    }

    if (!desc.cancelRootTranslationBone.empty())
    {
        if (auto* anim = mMesh->Animation())
        {
            anim->FixTranslation(desc.cancelRootTranslationBone);
        }
    }

    mMesh->SetYawOffset(Math::ToRadians(desc.yawOffsetDeg));
    mMesh->SetLocalScale(desc.scale);
    mMesh->SetLocalPositon(desc.meshOffset);
}

void Character::SetupCollider(const CharacterCreateInfo& desc)
{
    mCollider = GetActor()->CreateComponent<toy::ColliderComponent>();
    mCollider->GetBoundingVolume()->ComputeFromMeshComponent(mMesh);
    mCollider->GetBoundingVolume()->AdjustBoundingBox(desc.colliderOffset * desc.scale, desc.colliderScale);
    mCollider->SetFlags(desc.colliderFlags);
    mCollider->SetEnabled(true);

    TrackCollider(mCollider);
}

void Character::SetupCombatBoxes(const CharacterCreateInfo& desc)
{
    const uint32_t team = desc.colliderFlags & (toy::C_PLAYER_TEAM | toy::C_ENEMY_TEAM);
    const auto create = [&](const auto& part, uint32_t flag)
    {
        auto* box = GetActor()->CreateComponent<toy::ColliderComponent>();
        box->SetFlags(team | flag);
        box->SetIsTrigger(true);
        auto* bounds = box->GetBoundingVolume();
        const auto& offset = part.box.offset;
        const auto& scale = part.box.scale;
        const Vector3 center(offset[0], offset[1], offset[2]);
        const Vector3 size(scale[0], scale[1], scale[2]);
        if (part.bone.empty())
        {
            bounds->ComputeFromMeshComponent(mMesh);
            bounds->AdjustBoundingBox(center * desc.scale, size);
            box->OnTransformChanged();
        }
        else
        {
            if (!mMesh->GetMesh() || !mMesh->GetMesh()->BoneIndices().contains(part.bone))
            {
                throw std::runtime_error("Unknown collider bone: " + part.bone);
            }
            bounds->ComputeBoundingVolume(center - size, center + size);
            box->SetBoxWorldProvider([mesh = mMesh, bone = part.bone](Matrix4& world)
            {
                return mesh->BoneWorld(bone, world);
            });
        }
        return box;
    };
    for (const auto& part : desc.hurtboxes)
    {
        mHurtboxes.push_back(create(part, toy::C_HURTBOX));
    }
    for (const auto& part : desc.hitboxes)
    {
        auto* box = create(part, toy::C_HITBOX);
        box->SetHitParameters(desc.hitParameters);
        box->SetKnockback(desc.knockback);
        box->SetEnabled(false);
        mHitboxes.push_back(box);
    }
    for (const auto& window : desc.windows)
    {
        if (!mMesh->GetMesh() || static_cast<size_t>(window.clip) >= mMesh->GetMesh()->GetAnimationClips().size())
        {
            throw std::runtime_error("Unknown hit window clip: " + std::to_string(window.clip));
        }
    }
}

void Character::SetupGravity(const CharacterCreateInfo& desc)
{
    if (!desc.useGravity)
    {
        return;
    }

    mGravity = GetActor()->CreateComponent<toy::GravityComponent>();
    mGravity->SetEnableGroundPose(desc.enableGroundPose);
    mGravity->SetGravityAccel(desc.gravityAccel);
    mGravity->SetJumpSpeed(desc.jumpSpeed);

    TrackGravity(mGravity);
}

void Character::UseBehaviorMovement()
{
    if (mDirMove)
    {
        mDirMove->UseExternalInput(true);
    }
}

void Character::ApplyMovementInput(const toy::InputState& input)
{
    if (mDirMove)
    {
        mDirMove->ApplyInput(input);
    }
}

void Character::SetupMove()
{
    mDirMove   = GetActor()->CreateComponent<toy::DirMoveComponent>();
    mOrbitMove = GetActor()->CreateComponent<toy::OrbitMoveComponent>();

    mDirMove->SetIsMovable(true);
    mOrbitMove->SetIsMovable(false);
    mActiveMove = mDirMove;
}

void Character::SetupCamera(const CharacterCreateInfo& desc)
{
    mFollowCamera = GetActor()->CreateComponent<toy::FollowCameraComponent>();
    mOrbitCamera  = GetActor()->CreateComponent<toy::OrbitCameraComponent>();

    mOrbitCamera->SetWallCollisionEnabled(desc.orbitWallCollision);
    mFollowCamera->SetWallCollisionEnabled(desc.followWallCollision);
    mOrbitCamera->SetFreezeYInAir(desc.freezeCameraYInAir);
    mFollowCamera->SetFreezeYInAir(desc.freezeCameraYInAir);

    // どちらをアクティブにするかは Game Logic が OnPlayModeChanged() を
    // 受けて判断・実行する（Character はカメラ切換えの実行責務を持たない）。
}

//=============================================================================
// 毎フレーム処理
//=============================================================================
void Character::OnUpdate(float deltaTime)
{
    for (auto* part : mHurtboxes)
    {
        if (!part->GetEnabled())
        {
            continue;
        }
        const auto contacts = part->Contacts();
        for (const auto& contact : contacts)
        {
            auto* other = contact.Resolve();
            if (!other || !other->HasFlag(toy::C_HITBOX))
            {
                continue;
            }
            OnCollision().Emit({other, part});
            if (!IsActive())
            {
                return;
            }
        }
    }
    mPreviousHitboxes.swap(mCurrentHitboxes);
    mCurrentHitboxes.clear();

    UpdatePresentation();
    if (IsHitStopping())
    {
        // 停止がフレーム途中で終わる場合は、残り時間だけノックバックとロックオンの更新に使う。
        deltaTime = mCombat.ConsumeHitStop(deltaTime);
        if (IsHitStopping())
        {
            if (mLockOn)
            {
                mLockOn->ValidateTarget();
                if (mLockOn->GetMode() == LockOnController::Mode::Free && mWasLocked)
                {
                    UpdateMode();
                }
            }
            return;
        }
        mMesh->Animation()->Resume();
    }
    if (mCombat.IsKnockedBack() && !MoveUntilWall(mCombat.AdvanceKnockback(deltaTime)))
    {
        mCombat.StopKnockback();
    }
    UpdateMovableRecovery();

    if (mLockOn)
    {
        mLockOn->Update(deltaTime, mCombat.IsAttacking(), mMovable);
    }
    if (mDesc.control == CharacterCreateInfo::Control::Player)
    {
        UpdateMode();
    }
}

//-----------------------------------------------------------------------------
// UpdateMode
//  ロック中は対象を中心とした移動、解除中は方向入力による移動を有効にする。
//  初回とロック状態の変更時に OnPlayModeChanged() で通知する。
//-----------------------------------------------------------------------------
void Character::UpdateMode()
{
    // 再選択待ちの間は Free を通知せず、次の相手へ直接切り替える。
    if (IsGuarding() || mDodgeOwner || (mLockOn && mLockOn->GetMode() == LockOnController::Mode::Retargeting))
    {
        mOrbitMove->SetIsMovable(false);
        mDirMove->SetIsMovable(false);
        return;
    }

    const bool locked = IsTargetLocked();

    if (locked)
    {
        mDirMove->SetIsMovable(false);

        mOrbitMove->SetIsMovable(IsMovable());
        mActiveMove = mOrbitMove;
    }
    else
    {
        mOrbitMove->SetIsMovable(false);
        mDirMove->SetIsMovable(IsMovable());

        mActiveMove = mDirMove;
    }

    if (locked != mWasLocked || !mPlayModeEventEmitted)
    {
        mWasLocked            = locked;
        mPlayModeEventEmitted = true;
        mOnPlayModeChanged.Emit(PlayModeEvent{ locked });
    }
}

void Character::UpdateMovableRecovery()
{
    if (!mMesh)
    {
        return;
    }

    const auto* anim = mMesh->Animation();
    mCombat.UpdateAttack(*this);

    if (mMovable)
    {
        return;
    }
    if (anim->IsLooping() || anim->IsFinished())
    {
        mMovable = true;
        SetAttackColliderActive(false);
    }
}

//-----------------------------------------------------------------------------
// HandleCollision
//  自分の被弾部位が C_HITBOX（他者の攻撃コライダー）と接触したら、
//  チームが異なる場合だけ命中を通知する。フレンドリーファイア防止は
//  colliderFlags のチームビット（C_PLAYER_TEAM/C_ENEMY_TEAM）で判定する。
//-----------------------------------------------------------------------------
void Character::HandleCollision(const CollisionEvent& event)
{
    toy::ColliderComponent* other = event.other;
    if (!other || !mCollider || !IsActive() || !event.self->GetEnabled())
    {
        return;
    }
    if (!other->HasFlag(toy::C_HITBOX))
    {
        return;
    }

    const uint32_t selfTeam = mCollider->GetFlags() & (toy::C_PLAYER_TEAM | toy::C_ENEMY_TEAM);
    if (selfTeam != 0 && other->HasAnyFlag(selfTeam))
    {
        return; // 同じチームからの攻撃は無視
    }

    // 単体弾は弾側が接触順に対象を一つ選んで通知する。
    if (dynamic_cast<Projectile*>(FromActor(other->GetOwner())))
    {
        return;
    }

    if (auto* attacker = dynamic_cast<Character*>(FromActor(other->GetOwner())))
    {
        auto& targets = attacker->mHitTargets;
        const auto id = GetTargetHandle().InstanceId();
        if (std::find(targets.begin(), targets.end(), id) == targets.end())
        {
            targets.push_back(id);
            DeliverHit(*event.self, *other);
        }
        return;
    }

    // 攻撃区間を持たない設置物などは接触が続く間に一度だけ通知する。
    if (std::find(mCurrentHitboxes.begin(), mCurrentHitboxes.end(), other) != mCurrentHitboxes.end())
    {
        return;
    }
    mCurrentHitboxes.push_back(other);
    if (std::find(mPreviousHitboxes.begin(), mPreviousHitboxes.end(), other) != mPreviousHitboxes.end())
    {
        return;
    }

    DeliverHit(*event.self, *other);
}

void Character::ReceiveColliderHit(const toy::ColliderComponent& hurtbox, const toy::ColliderComponent& initial)
{
    // 単体弾は既に対象を一体に絞っている。その個体内だけで部位を選ぶ。
    const auto* melee = dynamic_cast<Character*>(FromActor(initial.GetOwner()));
    const auto* selected = &hurtbox;
    const auto* strike = &initial;
    float multiplier = -1.f;
    for (size_t i = 0; i < mHurtboxes.size(); ++i)
    {
        const auto* part = mHurtboxes[i];
        const float value = mDesc.hurtboxes[i].damageMultiplier;
        if (!part->GetEnabled() || value <= multiplier)
        {
            continue;
        }
        const auto consider = [&](const toy::ColliderComponent& box)
        {
            const auto& contacts = box.Contacts();
            if ((part == &hurtbox && &box == &initial) ||
                std::any_of(contacts.begin(), contacts.end(), [part](const auto& contact)
                {
                    return contact.Resolve() == part;
                }))
            {
                selected = part;
                strike = &box;
                multiplier = value;
                return true;
            }
            return false;
        };
        if (!melee)
        {
            consider(initial);
            continue;
        }
        for (const auto* box : melee->mHitboxes)
        {
            if (box->GetEnabled() && consider(*box))
            {
                break;
            }
        }
    }
    if (multiplier < 0.f)
    {
        return;
    }
    const auto& attack = *strike;
    auto hit = MakeColliderHit(*selected, attack);
    if (const auto damage = hit.parameters.GetInt("damage"); damage && *damage > 0)
    {
        const double scaled = std::round(static_cast<double>(*damage) * multiplier);
        hit.parameters.SetInt("damage", static_cast<int>(std::min<double>(scaled, std::numeric_limits<int>::max())));
    }
    Vector3 direction = GetPosition() - hit.attacker->GetPosition();
    direction.y = 0.0f;
    if (direction.LengthSq() < Math::NearZeroEpsilon)
    {
        direction = hit.attacker->GetForward();
        direction.y = 0.0f;
    }
    if (direction.LengthSq() > Math::NearZeroEpsilon)
    {
        direction.Normalize();
    }
    const auto* source = FromActor(hit.attacker);
    const auto attackerHandle = source ? source->GetDamageSource() : TargetHandle{};
    const auto result = DispatchHit(hit, direction, attackerHandle, attack.GetKnockback());
    if (!result)
    {
        return;
    }

    auto* attacker = dynamic_cast<Character*>(attackerHandle.Resolve());
    if (!attacker || std::find(attacker->mHitboxes.begin(), attacker->mHitboxes.end(), &attack) == attacker->mHitboxes.end())
    {
        return;
    }
    attacker->mOnAttackHit.Emit(AttackHitEvent{GetActor(), hit.position, result->amount, result->remainingHp});
}

} // namespace toy::kit
