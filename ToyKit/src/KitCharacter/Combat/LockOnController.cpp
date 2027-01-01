#include "KitCharacter/Combat/LockOnController.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "KitWorld/Prefab/Prefab.h"
#include "Engine/Core/Application.h"
#include "Physics/ColliderComponent.h"
#include "Physics/PhysWorld.h"

#include <algorithm>
#include <utility>

namespace toy::kit {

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
    if (mCandidates.empty() && mMode == Mode::Free)
    {
        return;
    }
    mCandidates.clear();
    ClearLock(Mode::Free);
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

bool LockOnController::CheckObserver()
{
    if (mObserver.IsActive() && !mObserver.IsDefeated())
    {
        return true;
    }
    Reset();
    return false;
}

void LockOnController::Refresh(bool limitRange)
{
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
    // 左右の切り替えは画面上の並びに従う。同じ X 座標なら検出順を保つ。
    std::stable_sort(mCandidates.begin(), mCandidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.screenX < b.screenX; });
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
    if (attacking || mMode == Mode::Retargeting || !CheckObserver())
    {
        return false;
    }
    Refresh(true);
    ChooseInitial();
    mSelectionChanged.Emit(*this);
    return mMode == Mode::Locked;
}

void LockOnController::Select(Direction direction, bool attacking)
{
    if (attacking || mMode == Mode::Retargeting ||
        (mMode == Mode::Locked && !LockedCollider()) || !CheckObserver())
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
    }
    else
    {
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
    mSelectionChanged.Emit(*this);
}

void LockOnController::Lock(TargetHandle target)
{
    auto* next = target.Resolve();
    if (!Body(next))
    {
        return;
    }
    mTarget = target;
    mMode = Mode::Locked;
    mLostTime = 0;
}

void LockOnController::ClearLock(Mode next)
{
    mTarget = {};
    mMode = next;
    mLostTime = 0;
}

void LockOnController::Release()
{
    if (mMode != Mode::Free)
    {
        ClearLock(Mode::Free);
        mSelectionChanged.Emit(*this);
    }
}

bool LockOnController::DropInvalidTarget()
{
    if (mMode != Mode::Locked || LockedCollider())
    {
        return false;
    }
    const auto* target = mTarget.Resolve();
    // 自動で選び直すのは撃破を確認できたときだけ。参照が失効した場合は解除する。
    const bool retry = mAutoRetarget && target && target->IsDefeated();
    ClearLock(retry ? Mode::Retargeting : Mode::Free);
    return true;
}

void LockOnController::ValidateTarget()
{
    if (CheckObserver() && DropInvalidTarget())
    {
        mSelectionChanged.Emit(*this);
    }
}

void LockOnController::Update(float dt, bool attacking, bool movable)
{
    if (!CheckObserver())
    {
        return;
    }
    const bool changed = DropInvalidTarget();
    // 攻撃中の再選択待ちは、待機へ移った時点でのみ通知する。
    if (mMode == Mode::Retargeting)
    {
        if (attacking)
        {
            if (changed)
            {
                mSelectionChanged.Emit(*this);
            }
            return;
        }
        ClearLock(Mode::Free);
        TryLock(false);
        return;
    }
    Refresh(false);
    UpdateRange(dt, attacking, movable);
    mSelectionChanged.Emit(*this);
}

void LockOnController::UpdateRange(float dt, bool attacking, bool movable)
{
    auto* target = mTarget.Resolve();
    if (!target)
    {
        return;
    }
    // 距離超過は即時解除。候補から外れた場合の猶予は、移動可能かつ攻撃中でない間だけ進む。
    if ((target->GetPosition() - mObserver.GetPosition()).LengthSq() > mBreakSq)
    {
        ClearLock(Mode::Free);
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
            ClearLock(Mode::Free);
        }
    }
}

} // namespace toy::kit
