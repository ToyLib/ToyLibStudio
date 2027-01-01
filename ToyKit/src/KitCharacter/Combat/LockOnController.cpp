#include "KitCharacter/Combat/LockOnController.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "KitPrefab/Prefab.h"
#include "Engine/Core/Application.h"
#include "Physics/ColliderComponent.h"
#include "Physics/PhysWorld.h"

#include <algorithm>
#include <utility>

namespace toy::kit {

using Marker = Prefab::TargetMarker;

LockOnController::LockOnController(Prefab& observer, const CharacterCreateInfo& desc, ProjectX project)
    : mObserver(observer), mProject(std::move(project)),
      mBreakSq(desc.lockBreakDist * desc.lockBreakDist), mGrace(desc.lockLostGraceSec),
      mNearest(desc.preferNearestLockOnTarget), mAutoRetarget(desc.autoRetargetOnDefeat)
{
}

const toy::ColliderComponent* LockOnController::Body(Prefab* target)
{
    if (!target || !target->IsActive() || target->IsDefeated())
    {
        return nullptr;
    }
    return target->GetBodyCollider();
}

const toy::ColliderComponent* LockOnController::LockedCollider() const
{
    return Body(mTarget.Resolve());
}

LockOnController::~LockOnController()
{
    Reset();
}

void LockOnController::Reset()
{
    for (const auto& candidate : mCandidates)
    {
        if (auto* target = candidate.target.Resolve())
        {
            target->SetTargetMarker(mObserver, Marker::None);
        }
    }
    mCandidates.clear();
    mPrevious.clear();
    mTarget = {};
    mMode = Mode::Free;
    mLostTime = 0;
    mSelectionChanged.Emit(*this);
}

void LockOnController::VisitCandidates(const std::function<void(Prefab&, bool)>& visit) const
{
    const auto* locked = mTarget.Resolve();
    for (const auto& candidate : mCandidates)
    {
        auto* target = candidate.target.Resolve();
        if (Body(target))
        {
            visit(*target, target == locked);
        }
    }
}

bool LockOnController::Contains(const Prefab* target) const
{
    return std::any_of(mCandidates.begin(), mCandidates.end(),
        [target](const Candidate& c) { return c.target.Resolve() == target; });
}

void LockOnController::Refresh(bool limitRange)
{
    if (!mObserver.IsActive() || mObserver.IsDefeated())
    {
        Reset();
        return;
    }
    mPrevious.swap(mCandidates);
    mCandidates.clear();
    const auto* world = mObserver.GetApp()->GetPhysWorld();
    for (const auto& hit : mObserver.GetSensorHits())
    {
        const auto* col = world->ResolveViewHit(hit);
        if (!col)
        {
            continue;
        }
        auto* target = Prefab::FromActor(col->GetOwner());
        // 表示・追尾に使う本体だけを採用し、同じ個体の別部位を重複させない。
        if (Body(target) != col)
        {
            continue;
        }
        const float distSq = (target->GetPosition() - mObserver.GetPosition()).LengthSq();
        if (limitRange && distSq > mBreakSq)
        {
            continue;
        }
        if (auto x = mProject(*col))
        {
            mCandidates.push_back({target->GetTargetHandle(), *x, distSq});
        }
    }
    for (const auto& old : mPrevious)
    {
        auto* target = old.target.Resolve();
        if (target && !Contains(target))
        {
            target->SetTargetMarker(mObserver, Marker::None);
        }
    }
    mPrevious.clear();
    const auto* locked = mTarget.Resolve();
    for (const auto& candidate : mCandidates)
    {
        if (auto* target = candidate.target.Resolve())
        {
            target->SetTargetMarker(mObserver, target == locked ? Marker::Locked : Marker::Candidate);
        }
    }

    // 左右の切り替えは画面上の並びに従う。同じ X 座標なら検出順を保つ。
    std::stable_sort(mCandidates.begin(), mCandidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.screenX < b.screenX; });
    mSelectionChanged.Emit(*this);
}

void LockOnController::ChooseInitial()
{
    if (mCandidates.empty())
    {
        return;
    }
    const auto& choice = mNearest
        ? *std::min_element(mCandidates.begin(), mCandidates.end(),
            [](const Candidate& a, const Candidate& b) { return a.distanceSq < b.distanceSq; })
        : mCandidates[mCandidates.size() / 2];
    Lock(choice.target);
}

bool LockOnController::TryLock(bool attacking)
{
    if (mMode == Mode::Locked)
    {
        return LockedCollider() != nullptr;
    }
    if (attacking || mMode == Mode::Retargeting)
    {
        return false;
    }
    Refresh(true);
    ChooseInitial();
    return mMode == Mode::Locked;
}

void LockOnController::Select(Direction direction, bool attacking)
{
    if (attacking || mMode == Mode::Retargeting || (mMode == Mode::Locked && !LockedCollider()))
    {
        return;
    }
    Refresh(true);
    const auto* current = mTarget.Resolve();
    auto it = std::find_if(mCandidates.begin(), mCandidates.end(),
        [current](const Candidate& c) { return c.target.Resolve() == current; });
    if (it == mCandidates.end())
    {
        ChooseInitial();
        return;
    }
    if (direction == Direction::Left && it != mCandidates.begin())
    {
        --it;
    }
    if (direction == Direction::Right && it + 1 != mCandidates.end())
    {
        ++it;
    }
    Lock(it->target);
}

void LockOnController::Lock(TargetHandle target)
{
    auto* next = target.Resolve();
    if (!Body(next))
    {
        return;
    }
    if (next != mTarget.Resolve())
    {
        Release();
    }
    mTarget = target;
    mMode = Mode::Locked;
    mLostTime = 0;
    next->SetTargetMarker(mObserver, Marker::Locked);
    mSelectionChanged.Emit(*this);
}

void LockOnController::Release()
{
    auto* target = mTarget.Resolve();
    if (target && target->mMarkerOwner.Resolve() == &mObserver)
    {
        target->SetTargetMarker(mObserver, Body(target) && Contains(target) ? Marker::Candidate : Marker::None);
    }
    mTarget = {};
    mMode = Mode::Free;
    mLostTime = 0;
    mSelectionChanged.Emit(*this);
}

void LockOnController::ValidateTarget()
{
    if (!mObserver.IsActive() || mObserver.IsDefeated())
    {
        Reset();
        return;
    }
    if (mMode != Mode::Locked || LockedCollider())
    {
        return;
    }
    const auto* target = mTarget.Resolve();
    // 自動で選び直すのは撃破を確認できたときだけ。参照が失効した場合は解除する。
    const bool retry = mAutoRetarget && target && target->IsDefeated();
    Release();
    if (retry)
    {
        mMode = Mode::Retargeting;
    }
}

void LockOnController::Update(float dt, bool attacking, bool movable)
{
    ValidateTarget();
    // 攻撃の途中で別の相手に向き直らないよう、攻撃終了まで再選択を待つ。
    if (mMode == Mode::Retargeting)
    {
        if (attacking)
        {
            return;
        }
        Release();
        TryLock(false);
        return;
    }
    Refresh(false);
    auto* target = mTarget.Resolve();
    if (!target)
    {
        return;
    }
    // 距離超過は即時解除。候補から外れた場合の猶予は、移動可能かつ攻撃中でない間だけ進む。
    if ((target->GetPosition() - mObserver.GetPosition()).LengthSq() > mBreakSq)
    {
        Release();
        return;
    }
    if (Contains(target))
    {
        mLostTime = 0;
    }
    else if (movable && !attacking)
    {
        mLostTime += dt;
        if (mLostTime > mGrace)
        {
            Release();
        }
    }
}

} // namespace toy::kit
