#include "FlightPhase.h"
#include "PresetBehaviors.h"
#include "KitEvent/StandardEvents.h"
#include <cmath>
#include <cstdlib>

namespace toy::kit::runtime {
namespace {
using Context = BehaviorContext;

float Random(float low, float high)
{
    return low + (high - low) * (std::rand() / (RAND_MAX + 1.0));
}

float Side() { return Random(0, 1) < .5f ? -1.f : 1.f; }

void Watch(Context& c)
{
    c.RequestSlot("idle");
    c.RequestSlot("faceTarget");
}

void Adjust(Context& c, float stop, float speed)
{
    c.RequestSlot("adjustDistance", nullptr, {.speed = speed, .stopDistance = stop});
}

// State の再入場でのみローカル状態を初期化する。Resume では保持する。
template<class T>
struct Preset : Behavior
{
    void Lifecycle(Context& c, Phase phase) final
    {
        if (phase == Phase::Enter)
        {
            auto& self = static_cast<T&>(*this);
            self = T{};
            self.Enter(c);
        }
    }
    void Enter(Context&) {}
};

struct Idle : Behavior
{
    void Tick(Context& c, float) override { c.RequestSlot("idle"); }
};

struct PatrolOrWatch : Preset<PatrolOrWatch>
{
    void Enter(Context& c)
    {
        c.RequestSlot("idle");
    }

    void Tick(Context& c, float) override
    {
        if (c.Trait("hasPatrol") == 1)
        {
            c.RequestSlot("patrol");
        }
        else if (c.CanSee())
        {
            c.RequestSlot("faceTarget");
        }
    }
};

struct IdleSequence
{
    std::vector<std::string> mActions;
    int mIndex{};
    int mDirection{1};
    ActionHandle mHandle{};
    float mLeft{};

    void Wait(Context& c)
    {
        mHandle = {};
        mLeft = Random(c.Param("waitMin"), c.Param("waitMax"));
    }

    void Enter(Context& c)
    {
        for (const auto* slot : {"variationA", "variationB", "variationC", "variationD"})
        {
            if (c.HasSlot(slot))
            {
                mActions.emplace_back(slot);
            }
        }
        if (mActions.size() > 1 && c.Param("randomFirst") == 1)
        {
            mIndex = std::rand() % static_cast<int>(mActions.size());
        }
        Wait(c);
        c.RequestSlot("idle");
    }

    void Advance(Context& c)
    {
        const int count = static_cast<int>(mActions.size());
        if (count < 2)
        {
            return;
        }
        if (c.Param("selectionMode") == 2)
        {
            mIndex = c.Param("avoidRepeat") == 1 ? (mIndex + 1 + std::rand() % (count - 1)) % count
                                                 : std::rand() % count;
        }
        else if (c.Param("selectionMode") == 1)
        {
            mIndex = (mIndex + 1) % count;
        }
        else
        {
            if (mIndex == 0 || mIndex == count - 1)
            {
                mDirection = mIndex == 0 ? 1 : -1;
            }
            mIndex += mDirection;
        }
    }

    void Cancel(Context& c)
    {
        if (mHandle)
        {
            c.Cancel(mHandle);
            Wait(c);
        }
    }

    void Tick(Context& c, float dt)
    {
        if (mHandle)
        {
            if (c.Status(mHandle).status == ActionStatus::Running)
            {
                return;
            }
            Wait(c);
        }
        mLeft -= dt;
        if (mLeft > 0 || mActions.empty())
        {
            c.RequestSlot("idle");
        }
        else
        {
            const auto receipt = c.RequestSlot(mActions[mIndex]);
            if (receipt.result == ActionResult::Started)
            {
                mHandle = receipt.handle;
                Advance(c);
            }
            else
            {
                Wait(c);
            }
        }
    }
};

struct IdleVariation : Preset<IdleVariation>
{
    IdleSequence mRest{};

    void Enter(Context& c)
    {
        mRest.Enter(c);
    }

    void Tick(Context& c, float dt) override
    {
        mRest.Tick(c, dt);
        if (!mRest.mHandle && c.Param("watchTarget") == 1 && c.HasSlot("faceTarget") && c.Distance())
        {
            c.RequestSlot("faceTarget");
        }
    }
};

struct Patrol : Behavior
{
    void Tick(Context& c, float) override
    {
        c.RequestSlot(c.Trait("hasPatrol") == 1 ? "patrol" : "idle");
    }
};

struct ReturnHome : Behavior
{
    void Tick(Context& c, float) override
    {
        c.RequestSlot("returnHome");
        if (c.OffsetDistance() <= c.Param("arrivalDistance"))
        {
            c.EmitSignalSlot("arrived");
        }
    }
};

struct WatchTarget : Behavior
{
    void Tick(Context& c, float) override
    {
        c.RequestSlot("idle");
        if (auto d = c.Distance(); d && *d <= c.Param("noticeDistance"))
        {
            c.RequestSlot("faceTarget");
        }
    }
};

struct Flee : Preset<Flee>
{
    bool running{};
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        if (!d || *d >= c.Param("safeDistance"))
        {
            running = false;
        }
        else if (*d <= c.Param("escapeDistance"))
        {
            running = true;
        }
        c.RequestSlot(running ? "flee" : "idle");
    }
};

struct FollowLeader : Preset<FollowLeader>
{
    bool moving{};
    void Tick(Context& c, float) override
    {
        const float stop = c.Param("stopDistance");
        moving = c.Trait("routeBlocked").value_or(0) > 0 ||
                 c.Trait("leaderDistance").value_or(-1) > (moving ? stop : c.Param("followDistance"));
        if (moving)
        {
            c.RequestSlot("followLeader", nullptr, {.stopDistance = stop});
        }
        else
        {
            c.RequestSlot("idle");
        }
    }
};

template<bool Friendly>
struct Approach : Preset<Approach<Friendly>>
{
    bool greeted{};
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        const float stop = c.Param(Friendly ? "greetDistance" : "stopDistance");
        if (!d || *d > c.Param("noticeDistance"))
        {
            greeted = false;
            c.RequestSlot("idle");
        }
        else if (!greeted && *d > stop + (Friendly ? .001f : 0.f))
        {
            Adjust(c, stop, c.Param("approachSpeed"));
        }
        else
        {
            Watch(c);
            if (Friendly && !greeted)
            {
                greeted = true;
                c.EmitSignal(Events::Character::Greeted);
            }
        }
    }
};

struct KeepDistance : Behavior
{
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        if (!d)
        {
            c.RequestSlot("idle");
        }
        else if (*d < c.Param("minDistance"))
        {
            Adjust(c, c.Param("minDistance"), c.Param("retreatSpeed"));
        }
        else if (*d > c.Param("maxDistance"))
        {
            Adjust(c, c.Param("maxDistance"), c.Param("approachSpeed"));
        }
        else
        {
            Watch(c);
        }
    }
};

struct Shy : Preset<Shy>
{
    bool moving{};
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        if (!d)
        {
            moving = false;
            c.RequestSlot("idle");
            return;
        }
        const float near = c.Param("escapeDistance"), far = c.Param("followDistance");
        const float comfort = (near + far) / 2;
        if (*d < near || *d > far)
        {
            moving = true;
        }
        else if (std::abs(*d - comfort) < .001f)
        {
            moving = false;
        }
        if (moving)
        {
            Adjust(c, comfort, c.Param(*d < comfort ? "escapeSpeed" : "followSpeed"));
        }
        else
        {
            Watch(c);
        }
    }
};

struct Territorial : Preset<Territorial>
{
    bool returning{};
    void Tick(Context& c, float) override
    {
        const float home = c.OffsetDistance(), radius = c.Param("guardRadius");
        const float stop = c.Param("stopDistance");
        auto d = c.Distance();
        const bool inside = d && c.TargetHomeDistance().value() <= radius;
        if (home < .05f)
        {
            returning = false;
        }
        else if (!inside || home > radius)
        {
            returning = true;
        }

        if (returning)
        {
            c.RequestSlot("walkToOffset", nullptr, {.speed = c.Param("returnSpeed")});
        }
        else if (!inside)
        {
            c.RequestSlot("idle");
        }
        else if (*d > stop + .001f)
        {
            Adjust(c, stop, c.Param("chaseSpeed"));
        }
        else
        {
            Watch(c);
        }
    }
};

struct Timid : Preset<Timid>
{
    enum Mode { Rest, Alert, Escape, Observe } mode{Rest};
    float left{};
    void Tick(Context& c, float dt) override
    {
        auto d = c.Distance();
        if (!d || *d >= c.Param("safeDistance"))
        {
            mode = Rest;
        }
        else if (mode == Rest && *d <= c.Param("noticeDistance"))
        {
            mode = Alert;
            left = c.Param("alertSec");
        }
        if (mode == Alert && (left -= dt) <= 0)
        {
            mode = Random(0, 1) < c.Param("fleeChance") ? Escape : Observe;
        }

        if (mode == Escape)
        {
            c.RequestSlot("flee");
        }
        else if (mode == Rest)
        {
            c.RequestSlot("idle");
        }
        else
        {
            Watch(c);
        }
    }
};

struct Playful : Preset<Playful>
{
    enum Mode { ApproachTarget, Circle, Away } mode{ApproachTarget};
    float left{}, side{};
    void Tick(Context& c, float dt) override
    {
        auto d = c.Distance();
        if (!d)
        {
            mode = ApproachTarget;
            c.RequestSlot("idle");
            return;
        }
        const float near = c.Param("playDistance"), far = near + c.Param("backOff");
        if (mode == ApproachTarget && std::abs(*d - near) < .01f)
        {
            mode = Circle;
            left = c.Param("circleSec");
            side = Side();
        }
        else if (mode == Circle && (left <= 0 || *d < .1f || *d >= far))
        {
            mode = Away;
        }
        if (mode == Away && *d >= far - .01f)
        {
            mode = ApproachTarget;
        }
        if (mode == Circle)
        {
            c.RequestSlot("strafe", nullptr, {.x = side});
            left -= dt;
        }
        else
        {
            Adjust(c, mode == Away ? far : near, c.Param("speed"));
        }
    }
};

WalkOffset Destination(float radius)
{
    const float angle = Random(0, 6.2831853f);
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

struct Wander : Preset<Wander>
{
    std::optional<WalkOffset> goal;
    float left{};
    void Enter(Context& c)
    {
        goal.reset();
        left = Random(c.Param("waitMin"), c.Param("waitMax"));
        c.RequestSlot("idle");
    }
    void Tick(Context& c, float dt) override
    {
        if (left <= 0)
        {
            if (goal)
            {
                Enter(c);
            }
            else
            {
                goal = Destination(c.Param("radius"));
                left = Random(c.Param("walkMin"), c.Param("walkMax"));
            }
        }
        if (goal)
        {
            goal->speed = std::max(.01f, c.OffsetDistance(goal->x, goal->z) / std::max(dt, left));
            c.RequestSlot("walkToOffset", nullptr, *goal);
        }
        left -= dt;
    }
};

struct WanderAndFlee : Preset<WanderAndFlee>
{
    enum class Mode { Roam, Alert, Run, Watch, Return };
    Mode mMode{Mode::Roam};
    Wander mWander{};
    float mTimer{};

    void Enter(Context& c)
    {
        mMode = Mode::Roam;
        mWander.Enter(c);
    }

    void Start(Context& c, Mode mode)
    {
        mMode = mode;
        if (mode == Mode::Run)
        {
            mTimer = Random(c.Param("fleeDurationMin"), c.Param("fleeDurationMax"));
        }
        else if (mode == Mode::Watch)
        {
            mTimer = Random(c.Param("observeDurationMin"), c.Param("observeDurationMax"));
        }
        else if (mode == Mode::Alert)
        {
            mTimer = Random(c.Param("alertMin"), c.Param("alertMax"));
        }
        else
        {
            mTimer = 0;
        }
    }

    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Distance();
        const bool close = distance && *distance <= c.Param("stopRange");
        const bool near = distance && *distance <= c.Param("resumeFleeDistance");
        const float safe = c.Param("safeDistance");
        if (mMode == Mode::Roam)
        {
            if (!close && c.CanSee())
            {
                const float chance = c.Param(c.Trait("healthRatio").value_or(1.f) < 1.f ? "injuredFleeChance" : "fleeChance");
                Start(c, near || Random(0, 1) < chance ? Mode::Run : Mode::Alert);
            }
        }
        else if (mMode == Mode::Return)
        {
            if (distance && *distance <= safe)
            {
                Start(c, Mode::Watch);
            }
            else if (c.OffsetDistance() <= .1f)
            {
                Enter(c);
            }
        }
        else if (!distance || *distance > c.Param("loseDistance"))
        {
            Start(c, Mode::Return);
        }
        else if (close)
        {
            Enter(c);
        }
        else if (mTimer <= 0)
        {
            if (mMode == Mode::Run)
            {
                Start(c, Mode::Watch);
            }
            else if (near)
            {
                Start(c, Mode::Run);
            }
            else if (mMode == Mode::Alert)
            {
                Start(c, Mode::Watch);
            }
            else if (*distance > safe)
            {
                Start(c, Mode::Return);
            }
        }

        // 停止範囲内では徘徊の残り時間を維持する。
        if (mMode == Mode::Roam)
        {
            if (close)
            {
                c.RequestSlot("idle");
            }
            else
            {
                mWander.Tick(c, dt);
            }
            return;
        }
        mTimer -= dt;
        switch (mMode)
        {
            case Mode::Run: c.RequestSlot("flee"); break;
            case Mode::Alert: c.RequestSlot("alert"); break;
            case Mode::Watch: c.RequestSlot("observe"); break;
            case Mode::Return: c.RequestSlot("returnHome"); break;
            case Mode::Roam: break;
        }
    }
};

struct Lazy : Preset<Lazy>
{
    std::optional<WalkOffset> goal;
    float left{};
    void Enter(Context& c)
    {
        goal.reset();
        left = c.Param("restSec");
    }
    void Tick(Context& c, float dt) override
    {
        left -= dt;
        if (goal)
        {
            if (left <= 0 || c.OffsetDistance(goal->x, goal->z) < .05f)
            {
                Enter(c);
            }
        }
        else if (left <= 0)
        {
            goal = Destination(c.Param("radius"));
            goal->speed = c.Param("walkSpeed");
            left = c.Param("walkSec");
        }
        if (goal)
        {
            c.RequestSlot("walkToOffset", nullptr, *goal);
        }
        else
        {
            c.RequestSlot("idle");
        }
    }
};

struct Chase : Preset<Chase>
{
    bool pursuing{};
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        const float stop = c.Param("stopDistance");
        pursuing = d && *d > stop && *d <= c.Param("loseDistance") && (pursuing || c.CanSee());
        if (pursuing)
        {
            c.RequestSlot("runToTarget", nullptr, {.speed = c.Param("moveSpeed"), .stopDistance = stop});
        }
        else
        {
            c.RequestSlot("idle");
        }
    }
};

struct Follow : Preset<Follow>
{
    enum Mode { Rest, Walk, Run } mode{Rest};
    void Tick(Context& c, float) override
    {
        auto d = c.Distance();
        const float stop = c.Param("stopDistance");
        if (!d || *d <= stop)
        {
            mode = Rest;
        }
        else if (*d >= c.Param("catchUpDistance"))
        {
            mode = Run;
        }
        else if ((mode == Run && *d <= c.Param("resumeDistance")) ||
                 (mode == Rest && *d >= c.Param("startDistance")))
        {
            mode = Walk;
        }

        if (mode == Rest)
        {
            c.RequestSlot("idle");
        }
        else if (mode == Run)
        {
            c.RequestSlot("runToTarget", nullptr, {.speed = c.Param("runSpeed"), .stopDistance = stop});
        }
        else
        {
            Adjust(c, stop, c.Param("walkSpeed"));
        }
    }
};

struct Guard : Preset<Guard>
{
    enum Mode { Rest, Alert, Pursue, Return } mode{Rest};
    float left{};
    void Tick(Context& c, float dt) override
    {
        auto d = c.Distance();
        const float radius = c.Param("guardRadius"), home = c.OffsetDistance(), stop = c.Param("stopDistance");
        const bool inside = d && *d <= c.Param("loseDistance") && home <= radius && c.TargetHomeDistance() <= radius;
        if (!inside)
        {
            mode = Return;
        }
        if (mode == Return && home < .05f)
        {
            mode = Rest;
        }
        if ((mode == Rest && inside && c.CanSee()) || (mode == Pursue && *d <= stop))
        {
            mode = Alert;
            left = c.Param("alertSec");
        }
        if (mode == Alert && left <= 0 && *d > stop)
        {
            mode = Pursue;
        }

        if (mode == Return)
        {
            c.RequestSlot("walkToOffset", nullptr, {.speed = c.Param("returnSpeed")});
        }
        else if (mode == Pursue)
        {
            c.RequestSlot("runToTarget", nullptr, {.speed = c.Param("chaseSpeed"), .stopDistance = stop});
        }
        else if (mode == Alert)
        {
            Watch(c);
            left -= dt;
        }
        else
        {
            c.RequestSlot("idle");
        }
    }
};

struct TimedFlee : Preset<TimedFlee>
{
    enum Mode { Rest, Escape, Observe } mode{Rest};
    float left{};
    void Tick(Context& c, float dt) override
    {
        auto d = c.Distance();
        const float stop = c.Param("stopRange");
        if (!d || *d > c.Param("loseDistance") || (stop > 0 && *d <= stop))
        {
            mode = Rest;
        }
        else if ((mode == Rest && c.CanSee()) ||
                 (mode == Observe && left <= 0 && *d <= c.Param("resumeFleeDistance")))
        {
            mode = Escape;
            left = Random(c.Param("fleeDurationMin"), c.Param("fleeDurationMax"));
        }
        else if (mode == Escape && left <= 0 && c.Param("fleeDurationMax") > 0)
        {
            mode = Observe;
            left = Random(c.Param("observeDurationMin"), c.Param("observeDurationMax"));
        }
        if (mode == Escape)
        {
            c.RequestSlot("flee");
        }
        else if (d)
        {
            Watch(c);
        }
        else
        {
            c.RequestSlot("idle");
        }
        left -= dt;
    }
};

// 攻撃中は同じハンドルを監視し、完了とキャンセルを区別する。
struct AerialFollow : Preset<AerialFollow>
{
    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Trait("leaderDistance").value_or(-1.f);
        const auto flight = static_cast<FlightPhase>(c.Trait("flight").value());
        const bool downhill = c.Trait("leaderGroundDrop") > c.Param("dropHeight");
        const float stop = downhill ? std::min(c.Param("stopDistance"), .5f) : c.Param("stopDistance");
        mMoving = distance > (downhill || mMoving ? stop : c.Param("followDistance"));
        if (flight == FlightPhase::AtAltitude)
        {
            if (mMoving)
            {
                StopHover(c);
                if (!mSliding || c.Trait("travelXZ") >= dt || distance < mClosest - .2f)
                {
                    mClosest = distance;
                    mBlocked = 0;
                }
                else
                {
                    mBlocked += dt;
                }
                if (mBlocked >= c.Param("blockedSec"))
                {
                    c.RequestSlot("land");
                }
                else
                {
                    c.RequestSlot("followLeader", nullptr, {.stopDistance = stop});
                    mSliding = true;
                }
                return;
            }
            mSliding = false;
            mRest += dt;
            if (distance < 0 || mRest >= c.Param("hoverSec"))
            {
                StopHover(c);
                mFlying = false;
                c.RequestSlot("land");
            }
            else if (!mHover)
            {
                const auto result = c.RequestSlot("playMotion", MotionRequest{.name = "hover", .loop = true});
                if (result.result == ActionResult::Started)
                {
                    mHover = result.handle;
                }
            }
            return;
        }
        if (flight != FlightPhase::Grounded)
        {
            return;
        }
        if (mFlying)
        {
            StopHover(c);
            mFlying = false;
            mWalk = c.Param("walkSec");
        }
        mWalk = std::max(0.f, mWalk - dt);
        if (!mMoving)
        {
            c.RequestSlot("idle");
        }
        else if (!mWalk && c.RequestSlot("takeOff").result == ActionResult::Started)
        {
            mFlying = true;
            mSliding = false;
            mBlocked = 0;
        }
        else
        {
            c.RequestSlot("followLeader", nullptr, {.stopDistance = stop});
        }
    }

private:
    void StopHover(Context& c)
    {
        if (mHover)
        {
            c.Cancel(mHover);
            mHover = 0;
        }
        mRest = 0;
    }

    bool mMoving{}, mFlying{}, mSliding{};
    float mClosest{}, mBlocked{}, mRest{}, mWalk{};
    ActionHandle mHover{};
};

struct RushAndMelee : Preset<RushAndMelee>
{
    void Enter(Context& c)
    {
        mCombo = c.Param("combo") == 1;
        mSide = mCombo ? Side() : 1.f;
    }

    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Distance();
        if (!distance && mCombo)
        {
            return;
        }
        mRushCooldown -= dt;
        if (mAction)
        {
            const auto status = c.Status(mAction).status;
            if (status == ActionStatus::Running || (!mCombo && status == ActionStatus::Suspended))
            {
                return;
            }
            mAction = 0;
            mCooldown = c.Param("attackCooldownSec");
            if (mRushing)
            {
                mCooldown = mCombo ? mCooldown * c.Param("comboFactor") : c.Param("rushRecovery");
            }
            else if (mCombo)
            {
                AfterMelee(c, status, *distance);
            }
        }
        if (!distance)
        {
            return;
        }
        mCooldown -= dt;
        if (mWait > 0)
        {
            mWait -= dt;
            if (mResting)
            {
                c.RequestSlot("observe");
            }
            else
            {
                c.RequestSlot("strafe", nullptr, {.x = mSide});
            }
            return;
        }
        if (!mCombo && mCooldown > 0)
        {
            c.RequestSlot("observe");
            return;
        }
        const float reach = mCombo ? c.Trait("meleeReach").value() : c.Param("attackRange");
        if (!mCombo || (mRushCooldown <= 0 && *distance >= c.Param("rushDistance") && *distance > reach))
        {
            if (Start(c, true))
            {
                mRushCooldown = c.Param("rushInterval");
                mHits = 0;
                return;
            }
        }
        if (mCombo)
        {
            c.RequestSlot("chase");
        }
        if (mCooldown <= 0 && *distance <= reach && Start(c, false))
        {
            return;
        }
        if (!mCombo)
        {
            c.RequestSlot("chase");
        }
    }

private:
    bool Start(Context& c, bool rushing)
    {
        const auto result = c.RequestSlot(rushing ? "rush" : "attack");
        if (result.result != ActionResult::Started)
        {
            return false;
        }
        mAction = result.handle;
        mRushing = rushing;
        return true;
    }

    void AfterMelee(Context& c, ActionStatus status, float distance)
    {
        if (status != ActionStatus::Completed || distance > 2 * c.Param("attackRange"))
        {
            mHits = 0;
            return;
        }
        const bool low = c.Trait("healthRatio").value_or(1.f) <= c.Param("lowHpRatio");
        if (++mHits < (low ? 3 : 2))
        {
            mCooldown *= c.Param("comboFactor");
            return;
        }
        mHits = 0;
        mResting = low;
        mWait = c.Param(low ? "observeSec" : "strafeSec");
        mSide = -mSide;
    }

    ActionHandle mAction{};
    bool mCombo{}, mRushing{}, mResting{};
    int mHits{};
    float mCooldown{}, mRushCooldown{}, mWait{}, mSide{};
};

bool Chance(float probability)
{
    return probability >= 1 || (probability > 0 && Random(0, 1) < probability);
}

struct RangedAndMelee : Preset<RangedAndMelee>
{
    enum class Response
    {
        Automatic,
        MeleeFirst,
        RetreatFirst,
        DodgeFirst,
        RangedOnly
    };

    void Tick(Context& c, float dt) override
    {
        const bool keep = c.Param("keepRange") == 1;
        const bool air = c.Trait("airborneAttack") == 1;
        const auto phase = air ? static_cast<FlightPhase>(c.Trait("flight").value()) : FlightPhase::Grounded;
        const auto distance = c.Distance();
        const float near = c.Param("shotNear");
        const float far = c.Param("shotFar");
        const auto response = static_cast<Response>(static_cast<int>(c.Param("closeResponse")));
        const bool melee = response != Response::RangedOnly && c.HasSlot("attack");
        const bool custom = response != Response::Automatic || !melee;
        if (mAction)
        {
            const auto status = c.Status(mAction).status;
            if (status == ActionStatus::Running || status == ActionStatus::Suspended)
            {
                return;
            }
            mAction = 0;
            if (mDodging)
            {
                mDodging = false;
            }
            else if (mAiming)
            {
                if (status == ActionStatus::Completed && Chance(c.Param("repositionChance")))
                {
                    mReposition = c.Param("repositionSec");
                    const auto mode = c.Param("repositionMode");
                    mPostSide = mode == 0 ? -mPostSide : mode == 1 ? Side() : 0;
                }
                c.RequestSlot("endAim");
                mAiming = false;
                return;
            }
            else if (keep)
            {
                mSide = -mSide;
            }
            else
            {
                mWait = c.Param("attackCooldownSec");
                mRetreat = c.Param("retreatSec");
            }
        }
        if (phase == FlightPhase::AtAltitude)
        {
            if (!mAiming)
            {
                mAiming = true;
                mAdjust = c.Param("adjustSec");
            }
            if (!distance || (!keep && (custom ? *distance < near : *distance <= c.Param("attackRange"))))
            {
                c.RequestSlot("endAim");
            }
            else if (keep && (*distance < near || *distance > far))
            {
                if (mAdjust <= 0)
                {
                    c.RequestSlot("endAim");
                    return;
                }
                mAdjust -= dt;
                Adjust(c, (near + far) / 2, c.Param(*distance < near ? "retreatSpeed" : "moveSpeed"));
            }
            else if (!keep || c.RequestSlot("waitForShot").result != ActionResult::Started)
            {
                Fire(c, dt, air);
            }
            return;
        }
        if (phase != FlightPhase::Grounded)
        {
            return;
        }
        if (!air && mAiming)
        {
            if (distance)
            {
                Fire(c, dt, air);
            }
            else
            {
                c.RequestSlot("endAim");
                mAiming = false;
            }
            return;
        }
        if (mAiming && keep)
        {
            mWait = .5f;
        }
        mAiming = false;
        if (!distance)
        {
            mReposition = 0;
            mTriedDodge = false;
            return;
        }
        mWait = std::max(0.f, mWait - dt);
        if (*distance >= near)
        {
            mTriedDodge = false;
        }
        if (mReposition > 0 && *distance >= near && *distance <= far)
        {
            mReposition -= dt;
            if (mPostSide == 0)
            {
                c.RequestSlot("retreat");
            }
            else
            {
                c.RequestSlot("strafe", nullptr, {.x = mPostSide});
            }
            return;
        }
        mReposition = 0;
        if (keep || custom)
        {
            if (*distance < near)
            {
                BackAway(c, *distance, response, melee);
                return;
            }
            mLast.reset();
            mSlash = false;
        }
        if (!keep)
        {
            if (c.RequestSlot("waitForShot").result == ActionResult::Started)
            {
                return;
            }
            if (mRetreat > 0 && *distance < near && (!mLast || *distance > *mLast + .001f))
            {
                mRetreat -= dt;
                mLast = *distance;
                c.RequestSlot("retreat");
                return;
            }
            mRetreat = 0;
            mLast.reset();
            if (mWait > 0)
            {
                c.RequestSlot("observe");
                return;
            }
        }
        if (*distance >= near && *distance <= far)
        {
            if (mWait > 0)
            {
                c.RequestSlot("strafe", nullptr, {.x = mSide});
            }
            else if (c.RequestSlot("beginAim").result == ActionResult::Started)
            {
                mAiming = true;
                mRetry = false;
                mShift = mAdjust = 0;
                mSide = -mSide;
                if (!air)
                {
                    Fire(c, dt, air);
                }
            }
            else
            {
                c.RequestSlot(keep ? "observe" : "chase");
            }
        }
        else if (melee && *distance <= c.Param("attackRange") && *distance <= c.Trait("meleeReach").value())
        {
            Start(c, "attack");
        }
        else
        {
            c.RequestSlot("chase");
        }
    }

private:
    bool Start(Context& c, const char* id)
    {
        const auto result = c.RequestSlot(id);
        if (result.result != ActionResult::Started)
        {
            return false;
        }
        mAction = result.handle;
        return true;
    }

    void BackAway(Context& c, float distance, Response response, bool melee)
    {
        // 一度距離を戻すまでは、壁際でも再抽選しない。
        if (response == Response::DodgeFirst && !mTriedDodge && distance <= c.Param("dodgeRange") && c.HasSlot("dodge"))
        {
            mTriedDodge = true;
            if (Chance(c.Param("dodgeChance")))
            {
                const auto receipt = c.RequestSlot("dodge", nullptr, {}, {}, {}, {}, DodgeRequest{0, -1, mSide});
                if (receipt.result == ActionResult::Started)
                {
                    mAction = receipt.handle;
                    mDodging = true;
                    mLast.reset();
                    return;
                }
            }
        }
        const bool stuck = mLast && distance <= *mLast + .001f;
        const bool first = response == Response::Automatic || response == Response::MeleeFirst;
        if (melee && (first || stuck) && !mSlash && distance <= c.Param("attackRange") && Start(c, "attack"))
        {
            mSlash = true;
        }
        else if (stuck)
        {
            c.RequestSlot("strafe", nullptr, {.x = mSide});
            mLast.reset();
        }
        else
        {
            c.RequestSlot("retreat");
            mLast = distance;
        }
    }

    void Fire(Context& c, float dt, bool air)
    {
        if (mShift > 0)
        {
            mShift -= dt;
            c.RequestSlot("seekShotPath", nullptr, {.x = mSide});
            return;
        }
        c.RequestSlot("aim");
        if (Start(c, "projectileAttack"))
        {
            return;
        }
        if (!mRetry && c.RequestSlot("seekShotPath", nullptr, {.x = mSide}).result == ActionResult::Started)
        {
            mRetry = true;
            mShift = c.Param("strafeSec") - dt;
        }
        else
        {
            c.RequestSlot("endAim");
            mAiming = air;
        }
    }

    ActionHandle mAction{};
    bool mDodging{}, mTriedDodge{};
    double mReposition{};
    float mPostSide{1.f};
    std::optional<float> mLast{};
    bool mAiming{}, mSlash{}, mRetry{};
    float mSide{1.f}, mWait{}, mRetreat{}, mShift{}, mAdjust{};
};

struct Dialogue : Behavior
{
    void Lifecycle(Context& c, Phase phase) override
    {
        if (phase == Phase::Enter)
        {
            Watch(c);
            if (c.Param("playTalkMotion") != 0)
            {
                const auto result = c.RequestSlot("playMotion", MotionRequest{"talk"});
                if (result.result == ActionResult::Started)
                {
                    mTalk = result.handle;
                }
            }
        }
        else if (phase == Phase::Exit && mTalk)
        {
            c.Cancel(mTalk);
            mTalk = 0;
        }
    }

private:
    ActionHandle mTalk{};
};

struct AdaptiveMelee : Preset<AdaptiveMelee>
{
    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Distance();
        if (!distance)
        {
            return;
        }
        mElapsed += dt;
        UpdateMode(c, *distance);

        // 切り替えたフレームから次の動作を要求する。
        switch (mMode)
        {
        case Mode::Chase:
            c.RequestSlot("chase");
            if (mElapsed >= c.Param("attackCooldownSec") && *distance <= c.Trait("meleeReach").value())
            {
                const auto result = c.RequestSlot("attack");
                if (result.result == ActionResult::Started)
                {
                    mAttack = result.handle;
                    mMode = Mode::Attack;
                }
            }
            break;
        case Mode::Attack:
            break;
        case Mode::Retreat:
            c.RequestSlot("retreat");
            break;
        case Mode::Observe:
            c.RequestSlot("observe");
            break;
        case Mode::Strafe:
            c.RequestSlot("strafe", nullptr, {.x = mSide});
            break;
        }
    }

private:
    enum class Mode
    {
        Chase, Attack, Retreat, Observe, Strafe
    };

    void Start(Mode mode)
    {
        mMode = mode;
        mElapsed = 0;
        if (mode == Mode::Strafe)
        {
            mSide = Side();
        }
    }

    void UpdateMode(Context& c, float distance)
    {
        if (mMode == Mode::Attack)
        {
            const auto status = c.Status(mAttack).status;
            if (status == ActionStatus::Running)
            {
                return;
            }
            mAttack = 0;
            if (status != ActionStatus::Completed || distance > 2 * c.Param("attackRange"))
            {
                Start(Mode::Chase);
                return;
            }
            const auto hp = c.Trait("healthRatio");
            const bool low = hp && *hp <= c.Param("lowHpRatio");
            const float chance = c.Param(low ? "lowHpRetreatChance" : "retreatChance");
            Start(Random(0, 1) < chance ? Mode::Retreat : Mode::Strafe);
        }
        else if (mMode == Mode::Retreat && mElapsed >= c.Param("retreatSec"))
        {
            Start(Mode::Observe);
        }
        else if (mMode == Mode::Observe && mElapsed >= c.Param("observeSec"))
        {
            Start(Random(0, 1) < c.Param("strafeAfterObserveChance") ? Mode::Strafe : Mode::Chase);
        }
        else if (mMode == Mode::Strafe && mElapsed >= c.Param("strafeSec"))
        {
            Start(Mode::Chase);
        }
    }

    Mode mMode{Mode::Chase};
    ActionHandle mAttack{};
    float mElapsed{};
    float mSide{};
};

bool AttackPending(Context& c, ActionHandle handle)
{
    const auto status = c.Status(handle).status;
    return status == ActionStatus::Running || status == ActionStatus::Suspended;
}

// 反応を予約した攻撃と、実行中の防御・攻撃の寿命を分ける。
template<class T>
struct CombatReaction : Preset<T>
{
    std::uint64_t mTarget{};
    // 対象を切り替えてから同じ相手に戻っても再抽選しない。
    std::map<std::uint64_t, std::uint64_t> mSeen;
    ActionHandle mAction{};
    std::optional<std::uint64_t> mDefenseTarget{};
    bool mPending{};
    bool mCounter{};
    double mDelay{};
    double mCooldown{};
    double mMove{};
    double mIdle{};

    void Tick(Context& c, float dt) override
    {
        auto& policy = static_cast<T&>(*this);
        const auto target = c.TargetId();
        const auto attack = c.TargetAttackId();
        const auto distance = c.Distance();
        if (target != mTarget)
        {
            mTarget = target;
            mCounter = mPending = false;
            if (mDefenseTarget)
            {
                mDefenseTarget = 0;
            }
            mIdle = mMove = 0;
        }
        if (mAction)
        {
            if (AttackPending(c, mAction))
            {
                return;
            }
            if (mDefenseTarget)
            {
                mCounter = *mDefenseTarget == target && distance && *distance <= c.Param("attackRange") &&
                    c.Status(mAction).status == ActionStatus::Completed &&
                    policy.CanCounter(c, mAction) && Chance(c.Param("counterChance"));
                mDelay = c.Param("counterDelaySec");
            }
            else
            {
                mCooldown = c.Param("attackCooldownSec");
                mMove = policy.MoveDuration(c);
            }
            mAction = {};
            mDefenseTarget.reset();
            mIdle = 0;
        }
        if (!distance)
        {
            return;
        }

        mCooldown = std::max(0.0, mCooldown - dt);
        const bool near = *distance <= c.Param("attackRange");
        if (mCounter && !near)
        {
            mCounter = false;
        }
        const bool threat = attack && *distance <= c.Param("reactionRange") && c.TargetFacingMe();
        if (attack && attack != mSeen[target])
        {
            mSeen[target] = attack;
            mPending = !mCounter && threat && Chance(c.Param("reactionChance"));
            if (mPending)
            {
                mDelay = c.Param("reactionDelaySec");
                mIdle = mMove = 0;
            }
        }
        mPending = mPending && threat;
        if (mPending || mCounter)
        {
            mDelay -= dt;
            if (mDelay > 0)
            {
                c.RequestSlot("observe");
                return;
            }
            if (mPending)
            {
                mPending = false;
                const auto receipt = policy.Defend(c);
                if (receipt.result == ActionResult::Started)
                {
                    mAction = receipt.handle;
                    mDefenseTarget = target;
                    return;
                }
                c.RequestSlot("observe");
                return;
            }
        }
        else if (mMove > 0)
        {
            mMove -= dt;
            policy.Move(c);
            return;
        }
        else if (!near)
        {
            mIdle = 0;
            c.RequestSlot("chase");
            return;
        }
        else
        {
            mIdle += dt;
            if (mCooldown > 0 || mIdle < c.Param("proactiveAttackSec"))
            {
                c.RequestSlot("observe");
                return;
            }
        }
        const auto receipt = c.RequestSlot(mCounter && c.HasSlot("counter") ? "counter" : "attack");
        mCounter = false;
        mIdle = 0;
        if (receipt.result == ActionResult::Started)
        {
            mAction = receipt.handle;
        }
    }
};

struct GuardAndCounter : CombatReaction<GuardAndCounter>
{
    ActionReceipt Defend(Context& c)
    {
        return c.RequestSlot("guard", nullptr, {}, {}, {}, {}, {}, GuardRequest{c.Param("guardDurationSec")});
    }

    bool CanCounter(Context& c, ActionHandle handle) const { return c.GuardSucceeded(handle); }
    float MoveDuration(Context& c) const { return c.HasSlot("retreat") ? c.Param("retreatSec") : 0; }
    void Move(Context& c) { c.RequestSlot("retreat"); }
};

struct DodgeAndCounter : CombatReaction<DodgeAndCounter>
{
    float mSide{1.f};

    ActionReceipt Defend(Context& c)
    {
        const int mode = static_cast<int>(c.Param("dodgeDirection"));
        const bool back = mode == 0 || (mode == 3 && Chance(c.Param("backwardChance")));
        const float side = mode == 2 ? mSide : Side();
        const auto direction = back ? DodgeRequest{0, -1, side} : DodgeRequest{side, 0, -side};
        const auto receipt = c.RequestSlot("dodge", nullptr, {}, {}, {}, {}, direction);
        if (receipt.result == ActionResult::Started)
        {
            mSide = -side;
        }
        return receipt;
    }

    bool CanCounter(Context&, ActionHandle) const { return true; }
    float MoveDuration(Context& c) const { return c.HasSlot("strafe") ? c.Param("strafeSec") : 0; }
    void Move(Context& c) { c.RequestSlot("strafe", nullptr, {.x = mSide}); }
};

struct MultiMelee : Preset<MultiMelee>
{
    ActionHandle mAction{};
    double mWait{};
    bool mCanFinish{};
    bool mFinishing{};

    void Tick(Context& c, float dt) override
    {
        if (mAction)
        {
            if (AttackPending(c, mAction))
            {
                return;
            }
            mAction = {};
            mWait = c.Param("attackCooldownSec");
            if (mFinishing)
            {
                mWait += c.Param("finisherExtraCooldownSec");
            }
        }
        const auto distance = c.Distance();
        if (!distance)
        {
            return;
        }
        mWait = std::max(0.0, mWait - dt);
        if (mWait > 0)
        {
            c.RequestSlot("observe");
            return;
        }
        if (*distance > c.Param("attackRange"))
        {
            c.RequestSlot("chase");
            return;
        }
        const float chance = c.Param("finisherChance");
        const bool finish = mCanFinish && c.HasSlot("finisher") &&
            (chance >= 1 || (chance > 0 && Random(0, 1) < chance));
        const bool close = *distance <= c.Param("closeRange") && c.HasSlot("closeAttack");
        const auto result = c.RequestSlot(finish ? "finisher" : close ? "closeAttack" : "attack");
        if (result.result == ActionResult::Started)
        {
            mAction = result.handle;
            mFinishing = finish;
            mCanFinish = !finish;
        }
        else
        {
            mWait = c.Param("retrySec");
        }
    }
};

struct StrafeAndAttack : Preset<StrafeAndAttack>
{
    ActionHandle mAction{};
    float mSide{};
    double mStep{};
    double mWait{};
    bool mAlternate{};
    bool mUsedClose{};

    void Enter(Context& c)
    {
        mAlternate = c.Param("alternateSide") != 0;
        if (mAlternate)
        {
            mSide = 1;
            mStep = c.Param("strafeSec");
        }
    }

    void Tick(Context& c, float dt) override
    {
        if (mAction)
        {
            if (AttackPending(c, mAction))
            {
                return;
            }
            mAction = {};
            mSide = mAlternate ? -mSide : 0;
            mStep = c.Param("strafeSec");
            mWait = c.Param("attackCooldownSec");
        }
        const auto distance = c.Distance();
        if (!distance)
        {
            if (!mAlternate)
            {
                Lifecycle(c, Phase::Enter);
                c.RequestSlot("idle");
            }
            return;
        }
        mWait = std::max(0.0, mWait - dt);
        const float range = c.Param("attackRange") > 0 ? c.Param("attackRange") : c.Trait("meleeReach").value();
        if (*distance > (c.Param("strafeRange") > 0 ? c.Param("strafeRange") : range))
        {
            if (!mAlternate)
            {
                mSide = 0;
            }
            c.RequestSlot("chase");
            return;
        }
        if (!mSide)
        {
            mSide = Side();
            mStep = c.Param("strafeSec");
        }
        if (mStep > 0 && (mAlternate || *distance >= .1f))
        {
            mStep -= dt;
            const auto result = c.RequestSlot("strafe", nullptr, {.x = mSide});
            if (result.result != ActionResult::Started && c.Param("reverseOnBlocked") != 0)
            {
                mSide = -mSide;
            }
            return;
        }
        if (mWait > 0 || *distance > range)
        {
            c.RequestSlot(mWait > 0 ? "observe" : "chase");
            return;
        }
        mUsedClose = c.HasSlot("closeAttack") && *distance <= c.Param("closeRange") &&
            (!mUsedClose || c.Param("avoidRepeat") == 0);
        const auto result = c.RequestSlot(mUsedClose ? "closeAttack" : "attack");
        if (result.result == ActionResult::Started)
        {
            mAction = result.handle;
        }
    }
};

struct Caster : Preset<Caster>
{
    enum class Pattern
    {
        CastOnly,
        Alternate,
        AfterCycle
    };

    Pattern mPattern{};
    ActionHandle mAction{};
    const char* mArts[4]{};
    int mCount{};
    int mNext{};
    bool mMelee{};
    double mElapsed{};
    double mDelay{};
    float mSide{};

    void Enter(Context& c)
    {
        if (c.HasSlot("melee"))
        {
            mPattern = static_cast<Pattern>(static_cast<int>(c.Param("castPattern")));
        }
        for (const char* slot : {"cast1", "cast2", "cast3", "cast4"})
        {
            if (c.HasSlot(slot))
            {
                mArts[mCount++] = slot;
            }
        }
        mMelee = mPattern == Pattern::Alternate;
        mDelay = c.Param("initialWaitSec");
    }

    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Distance();
        const bool alternate = mPattern == Pattern::Alternate;
        if (!mCount || (alternate && !distance))
        {
            return;
        }
        if (mAction)
        {
            if (AttackPending(c, mAction))
            {
                return;
            }
            mAction = {};
            mElapsed = 0;
            mDelay = c.Param("attackCooldownSec");
            if (alternate)
            {
                mMelee = !mMelee;
            }
            else if (mMelee)
            {
                mDelay += c.Param("cycleExtraCooldownSec");
            }
            mSide = 0;
            const float chance = c.Param("strafeAfterObserveChance");
            if (c.HasSlot("strafe") && chance > 0 && Random(0, 1) < chance)
            {
                mSide = Side();
            }
        }
        if (!distance)
        {
            return;
        }
        mElapsed += dt;
        if (mElapsed < mDelay)
        {
            c.RequestSlot("observe");
            return;
        }
        if (mSide && mElapsed < mDelay + c.Param("strafeSec"))
        {
            c.RequestSlot("strafe", nullptr, {.x = mSide});
            return;
        }
        const float timeout = c.Param("forceCastSec");
        if (alternate && timeout > 0 && mElapsed > timeout)
        {
            mMelee = false;
        }
        const float range = c.Param("castRange");
        if (!alternate && *distance > range)
        {
            c.RequestSlot("chase");
            return;
        }
        if (mMelee && *distance > (alternate ? c.Trait("meleeReach").value() : c.Param("attackRange")))
        {
            if (alternate)
            {
                c.RequestSlot("chase");
                return;
            }
            mMelee = false;
        }
        if (mMelee || *distance <= range)
        {
            const auto result = c.RequestSlot(mMelee ? "melee" : mArts[mNext]);
            if (result.result == ActionResult::Started)
            {
                mAction = result.handle;
                if (!mMelee)
                {
                    mNext = (mNext + 1) % mCount;
                }
                if (!alternate)
                {
                    mMelee = mPattern == Pattern::AfterCycle && !mMelee && mNext == 0;
                }
                return;
            }
        }
        c.RequestSlot("chase");
    }
};

struct PhasedMelee : Behavior
{
    ActionHandle mAction{};
    double mWait{};
    bool mAlternate{};
    bool mEnhanced{};
    bool mSpecial{};
    int mRemaining{};

    // 単精度の設定値の端数で再試行が1フレーム遅れないようにする。
    static double Seconds(float value)
    {
        return std::round(value * 1e6) / 1e6;
    }

    void Lifecycle(Context&, Phase phase) override
    {
        // 戦闘に入り直しても強化状態と大技の順番を引き継ぐ。
        if (phase == Phase::Enter)
        {
            mAction = {};
            mWait = 0;
            mAlternate = false;
        }
    }

    void Tick(Context& c, float dt) override
    {
        if (mAction)
        {
            if (AttackPending(c, mAction))
            {
                return;
            }
            mAction = {};
            mWait = c.Param("attackCooldownSec");
            if (mEnhanced)
            {
                mWait *= c.Param("phaseCooldownScale");
            }
            if (mSpecial)
            {
                mWait += Seconds(c.Param("specialExtraCooldownSec"));
            }
        }
        const auto distance = c.Distance();
        if (!distance)
        {
            return;
        }
        mWait = std::max(0.0, mWait - dt);
        if (mWait > 0)
        {
            c.RequestSlot("observe");
            return;
        }

        const bool change = !mEnhanced && c.Trait("healthRatio").value_or(1.f) <= c.Param("lowHpRatio");
        const bool playChange = change && c.HasSlot("phaseChange");
        if (change && !playChange)
        {
            mEnhanced = true;
        }
        const bool far = *distance > c.Param("attackRange");
        const bool ready = mEnhanced && mRemaining == 0;
        const bool leap = ready && far && *distance <= c.Param("leapRange") && c.HasSlot("leapAttack");
        const bool close = ready && !far && c.HasSlot("specialAttack");
        const char* slot = "attack";
        if (playChange)
        {
            slot = "phaseChange";
        }
        else if (leap)
        {
            slot = "leapAttack";
        }
        else if (far)
        {
            c.RequestSlot("chase");
            return;
        }
        else if (close)
        {
            slot = "specialAttack";
        }
        else if (mAlternate && c.HasSlot("alternateAttack"))
        {
            slot = "alternateAttack";
        }

        const auto receipt = c.RequestSlot(slot);
        if (receipt.result != ActionResult::Started)
        {
            mWait = Seconds(c.Param("retrySec"));
            return;
        }
        mAction = receipt.handle;
        mSpecial = leap || close;
        if (playChange)
        {
            mEnhanced = true;
        }
        else if (mSpecial)
        {
            mRemaining = static_cast<int>(c.Param("specialInterval"));
        }
        else
        {
            mAlternate = !mAlternate;
            mRemaining = std::max(0, mRemaining - 1);
        }
    }
};

struct ThreatenAndFlee : Preset<ThreatenAndFlee>
{
    enum class Mode
    {
        Waiting,
        Running,
        Watching
    };

    Mode mMode{Mode::Waiting};
    IdleSequence mRest{};
    ActionHandle mThreat{};
    bool mThreatened{};
    double mLeft{};

    void Enter(Context& c)
    {
        mRest.Enter(c);
    }

    void Flee(Context& c)
    {
        mRest.Cancel(c);
        mMode = Mode::Running;
        mLeft = Random(c.Param("fleeDurationMin"), c.Param("fleeDurationMax"));
    }

    void Tick(Context& c, float dt) override
    {
        const auto distance = c.Distance();
        const float stop = c.Param("stopRange");
        const bool lost = !distance || *distance > c.Param("loseDistance");
        if (mThreat)
        {
            if (c.Status(mThreat).status == ActionStatus::Running)
            {
                return;
            }
            mThreat = {};
            Flee(c);
        }
        if (lost || *distance >= c.Param("rearmRange"))
        {
            mThreatened = false;
        }
        if (lost || (stop > 0 && *distance <= stop))
        {
            mMode = Mode::Waiting;
        }
        else if (!mThreatened && *distance <= c.Param("threatenRange"))
        {
            mRest.Cancel(c);
            c.RequestSlot("faceTarget");
            const auto result = c.RequestSlot("threaten");
            if (result.result == ActionResult::Started)
            {
                mThreat = result.handle;
                mThreatened = true;
                return;
            }
            Flee(c);
        }
        else if (mMode == Mode::Waiting)
        {
            if (c.CanSee())
            {
                Flee(c);
            }
        }
        else if (mLeft <= 0)
        {
            if (mMode == Mode::Running)
            {
                mMode = Mode::Watching;
                mLeft = Random(c.Param("observeDurationMin"), c.Param("observeDurationMax"));
            }
            else if (*distance <= c.Param("resumeFleeDistance"))
            {
                Flee(c);
            }
        }

        if (mMode != Mode::Waiting)
        {
            mLeft -= dt;
        }
        if (mMode == Mode::Running)
        {
            c.RequestSlot("flee");
            return;
        }
        if (mMode == Mode::Waiting)
        {
            if (c.HasSlot("patrol") && c.Trait("hasPatrol") == 1)
            {
                c.RequestSlot("patrol");
                return;
            }
            mRest.Tick(c, dt);
        }
        else
        {
            c.RequestSlot("idle");
        }
        if (distance && !mRest.mHandle)
        {
            c.RequestSlot("faceTarget");
        }
    }
};

enum class Tactic { Aggressive, Coward, Berserker, Defensive, HitAndRun };

template<Tactic style>
struct Combat : Preset<Combat<style>>
{
    ActionHandle attack{};
    float elapsed{}, retreat{}, observe{};
    void Enter(Context& c)
    {
        if constexpr (style == Tactic::Aggressive || style == Tactic::Coward || style == Tactic::Berserker)
        {
            elapsed = c.Param("attackCooldownSec");
        }
    }
    void Tick(Context& c, float dt) override
    {
        if (attack)
        {
            auto status = c.Status(attack).status;
            if (status == ActionStatus::Running)
            {
                return;
            }
            attack = 0;
            elapsed = 0;
            if (style == Tactic::HitAndRun && status == ActionStatus::Completed)
            {
                retreat = c.Param("retreatSec");
                observe = c.Param("observeSec");
            }
        }
        auto d = c.Distance();
        if (!d)
        {
            this->Lifecycle(c, Phase::Enter);
            c.RequestSlot("idle");
            return;
        }
        const auto lowHp = [&] {
            auto ratio = c.Trait("healthRatio");
            return ratio && *ratio <= c.Param("lowHpRatio");
        };
        if (style == Tactic::Coward && lowHp())
        {
            c.RequestSlot(*d < c.Param("safeDistance") ? "flee" : "observe");
            return;
        }
        if (retreat > 0 || observe > 0)
        {
            c.RequestSlot(retreat > 0 ? "retreat" : "observe");
            (retreat > 0 ? retreat : observe) -= dt;
            return;
        }
        elapsed += dt;
        if (*d > c.Trait("meleeReach").value())
        {
            if (style == Tactic::Defensive)
            {
                elapsed = 0;
            }
            c.RequestSlot(style == Tactic::Defensive ? "observe" : "chase");
            return;
        }
        float interval = 0;
        if constexpr (style == Tactic::Defensive)
        {
            interval = c.Param("guardSec");
        }
        if constexpr (style == Tactic::Aggressive || style == Tactic::Coward || style == Tactic::Berserker)
        {
            interval = c.Param("attackCooldownSec");
            if (style == Tactic::Berserker && lowHp())
            {
                interval *= c.Param("rageFactor");
            }
        }
        if (elapsed < interval)
        {
            c.RequestSlot("observe");
            return;
        }
        const auto result = c.RequestSlot("attack");
        if (result.result == ActionResult::Started)
        {
            attack = result.handle;
        }
    }
};

template<class T>
std::unique_ptr<Behavior> Make(const character::BehaviorArgs&) { return std::make_unique<T>(); }
} // namespace

PresetFactory NativePreset(const std::string& id)
{
    static const std::map<std::string, PresetFactory> factories{
        {"ToyKit.Preset.AdaptiveMelee", Make<AdaptiveMelee>},
        {"ToyKit.Preset.AerialFollow", Make<AerialFollow>},
        {"ToyKit.Preset.AggressiveMelee", Make<Combat<Tactic::Aggressive>>},
        {"ToyKit.Preset.Berserker", Make<Combat<Tactic::Berserker>>},
        {"ToyKit.Preset.MultiMelee", Make<MultiMelee>},
        {"ToyKit.Preset.Caster", Make<Caster>},
        {"ToyKit.Preset.PhasedMelee", Make<PhasedMelee>},
        {"ToyKit.Preset.ThreatenAndFlee", Make<ThreatenAndFlee>},
        {"ToyKit.Preset.GuardAndCounter", Make<GuardAndCounter>},
        {"ToyKit.Preset.DodgeAndCounter", Make<DodgeAndCounter>},
        {"ToyKit.Preset.Chase", Make<Chase>},
        {"ToyKit.Preset.Coward", Make<Combat<Tactic::Coward>>},
        {"ToyKit.Preset.Curious", Make<Approach<false>>},
        {"ToyKit.Preset.DefensiveMelee", Make<Combat<Tactic::Defensive>>},
        {"ToyKit.Preset.Dialogue", Make<Dialogue>},
        {"ToyKit.Preset.Flee", Make<Flee>},
        {"ToyKit.Preset.Follow", Make<Follow>},
        {"ToyKit.Preset.FollowLeader", Make<FollowLeader>},
        {"ToyKit.Preset.Friendly", Make<Approach<true>>},
        {"ToyKit.Preset.Guard", Make<Guard>},
        {"ToyKit.Preset.HitAndRun", Make<Combat<Tactic::HitAndRun>>},
        {"ToyKit.Preset.Idle", Make<Idle>},
        {"ToyKit.Preset.KeepDistance", Make<KeepDistance>},
        {"ToyKit.Preset.Lazy", Make<Lazy>},
        {"ToyKit.Preset.PatrolOrWatch", Make<PatrolOrWatch>},
        {"ToyKit.Preset.IdleVariation", Make<IdleVariation>},
        {"ToyKit.Preset.Patrol", Make<Patrol>},
        {"ToyKit.Preset.Playful", Make<Playful>},
        {"ToyKit.Preset.RangedAndMelee", Make<RangedAndMelee>},
        {"ToyKit.Preset.ReturnHome", Make<ReturnHome>},
        {"ToyKit.Preset.RushAndMelee", Make<RushAndMelee>},
        {"ToyKit.Preset.Shy", Make<Shy>},
        {"ToyKit.Preset.StrafeAndAttack", Make<StrafeAndAttack>},
        {"ToyKit.Preset.Territorial", Make<Territorial>},
        {"ToyKit.Preset.TimedFlee", Make<TimedFlee>},
        {"ToyKit.Preset.Timid", Make<Timid>},
        {"ToyKit.Preset.WanderAndFlee", Make<WanderAndFlee>},
        {"ToyKit.Preset.Wander", Make<Wander>},
        {"ToyKit.Preset.WatchTarget", Make<WatchTarget>},
    };
    const auto it = factories.find(id);
    return it == factories.end() ? PresetFactory{} : it->second;
}
} // namespace toy::kit::runtime
