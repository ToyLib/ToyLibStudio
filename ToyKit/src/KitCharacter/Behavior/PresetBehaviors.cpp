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
    c.Request("ToyKit.Idle");
    c.Request("ToyKit.FaceTarget");
}

void Adjust(Context& c, float stop, float speed)
{
    c.Request("ToyKit.AdjustDistance", nullptr, {.speed = speed, .stopDistance = stop});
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
    void Tick(Context& c, float) override { c.Request("ToyKit.Idle"); }
};

struct Patrol : Behavior
{
    void Tick(Context& c, float) override
    {
        c.Request(c.Trait("hasPatrol") == 1 ? "ToyKit.Patrol" : "ToyKit.Idle");
    }
};

struct ReturnHome : Behavior
{
    void Tick(Context& c, float) override { c.Request("ToyKit.ReturnHome"); }
};

struct WatchTarget : Behavior
{
    void Tick(Context& c, float) override
    {
        c.Request("ToyKit.Idle");
        if (auto d = c.Distance(); d && *d <= c.Param("noticeDistance"))
        {
            c.Request("ToyKit.FaceTarget");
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
        c.Request(running ? "ToyKit.Flee" : "ToyKit.Idle");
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
            c.Request("ToyKit.FollowLeader", nullptr, {.stopDistance = stop});
        }
        else
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.WalkToOffset", nullptr, {.speed = c.Param("returnSpeed")});
        }
        else if (!inside)
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Flee");
        }
        else if (mode == Rest)
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Strafe", nullptr, {.x = side});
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
        c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.WalkToOffset", nullptr, *goal);
        }
        left -= dt;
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
            c.Request("ToyKit.WalkToOffset", nullptr, *goal);
        }
        else
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.RunToTarget", nullptr, {.speed = c.Param("moveSpeed"), .stopDistance = stop});
        }
        else
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Idle");
        }
        else if (mode == Run)
        {
            c.Request("ToyKit.RunToTarget", nullptr, {.speed = c.Param("runSpeed"), .stopDistance = stop});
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
            c.Request("ToyKit.WalkToOffset", nullptr, {.speed = c.Param("returnSpeed")});
        }
        else if (mode == Pursue)
        {
            c.Request("ToyKit.RunToTarget", nullptr, {.speed = c.Param("chaseSpeed"), .stopDistance = stop});
        }
        else if (mode == Alert)
        {
            Watch(c);
            left -= dt;
        }
        else
        {
            c.Request("ToyKit.Idle");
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
            c.Request("ToyKit.Flee");
        }
        else if (d)
        {
            Watch(c);
        }
        else
        {
            c.Request("ToyKit.Idle");
        }
        left -= dt;
    }
};

// 攻撃中は同じハンドルを監視し、完了とキャンセルを区別する。
enum class Tactic { Aggressive, Coward, Berserker, Defensive, HitAndRun, Strafe };

template<Tactic style>
struct Combat : Preset<Combat<style>>
{
    ActionHandle attack{};
    float elapsed{}, retreat{}, observe{}, side{}, strafe{};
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
            elapsed = side = 0;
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
            c.Request("ToyKit.Idle");
            return;
        }
        const auto lowHp = [&] {
            auto ratio = c.Trait("healthRatio");
            return ratio && *ratio <= c.Param("lowHpRatio");
        };
        if (style == Tactic::Coward && lowHp())
        {
            c.Request(*d < c.Param("safeDistance") ? "ToyKit.Flee" : "ToyKit.Observe");
            return;
        }
        if (retreat > 0 || observe > 0)
        {
            c.Request(retreat > 0 ? "ToyKit.Retreat" : "ToyKit.Observe");
            (retreat > 0 ? retreat : observe) -= dt;
            return;
        }
        elapsed += dt;
        if (*d > c.Trait("meleeReach").value())
        {
            side = 0;
            if (style == Tactic::Defensive)
            {
                elapsed = 0;
            }
            c.Request(style == Tactic::Defensive ? "ToyKit.Observe" : "ToyKit.Chase");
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
            c.Request("ToyKit.Observe");
            return;
        }
        if constexpr (style == Tactic::Strafe)
        {
            if (!side)
            {
                side = Side();
                strafe = c.Param("strafeSec");
            }
            if (strafe > 0 && *d >= .1f)
            {
                c.Request("ToyKit.Strafe", nullptr, {.x = side});
                strafe -= dt;
                return;
            }
        }
        const auto result = c.Request("ToyKit.Melee");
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
        {"ToyKit.Preset.AggressiveMelee", Make<Combat<Tactic::Aggressive>>},
        {"ToyKit.Preset.Berserker", Make<Combat<Tactic::Berserker>>},
        {"ToyKit.Preset.Chase", Make<Chase>},
        {"ToyKit.Preset.Coward", Make<Combat<Tactic::Coward>>},
        {"ToyKit.Preset.Curious", Make<Approach<false>>},
        {"ToyKit.Preset.DefensiveMelee", Make<Combat<Tactic::Defensive>>},
        {"ToyKit.Preset.Flee", Make<Flee>},
        {"ToyKit.Preset.Follow", Make<Follow>},
        {"ToyKit.Preset.FollowLeader", Make<FollowLeader>},
        {"ToyKit.Preset.Friendly", Make<Approach<true>>},
        {"ToyKit.Preset.Guard", Make<Guard>},
        {"ToyKit.Preset.HitAndRun", Make<Combat<Tactic::HitAndRun>>},
        {"ToyKit.Preset.Idle", Make<Idle>},
        {"ToyKit.Preset.KeepDistance", Make<KeepDistance>},
        {"ToyKit.Preset.Lazy", Make<Lazy>},
        {"ToyKit.Preset.Patrol", Make<Patrol>},
        {"ToyKit.Preset.Playful", Make<Playful>},
        {"ToyKit.Preset.ReturnHome", Make<ReturnHome>},
        {"ToyKit.Preset.Shy", Make<Shy>},
        {"ToyKit.Preset.StrafeAndAttack", Make<Combat<Tactic::Strafe>>},
        {"ToyKit.Preset.Territorial", Make<Territorial>},
        {"ToyKit.Preset.TimedFlee", Make<TimedFlee>},
        {"ToyKit.Preset.Timid", Make<Timid>},
        {"ToyKit.Preset.Wander", Make<Wander>},
        {"ToyKit.Preset.WatchTarget", Make<WatchTarget>},
    };
    const auto it = factories.find(id);
    return it == factories.end() ? PresetFactory{} : it->second;
}
} // namespace toy::kit::runtime
