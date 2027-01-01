#include "../ActionFactories.h"
#include <cmath>

namespace toy::kit::runtime {

class WaitAction final : public ActionInstance
{
public:
    bool TryStart(Character&, const ActionRequest& request) override
    {
        mRemaining = request.wait.duration;
        return std::isfinite(mRemaining) && mRemaining >= 0.f;
    }

    ActionStatus Update(Character&, float dt) override
    {
        mRemaining -= dt;
        return mRemaining <= 0 ? ActionStatus::Completed : ActionStatus::Running;
    }

private:
    double mRemaining{};
};

ActionSpec MakeWaitAction()
{
    ActionSpec spec{"Wait", "指定秒数だけ待つ", {}};
    spec.argument = ActionArgument::Wait;
    spec.policy.channels.clear();
    spec.create = [] { return std::make_unique<WaitAction>(); };
    return spec;
}

ActionSpec MakeIdleAction(int idle)
{
    return {"Idle", "待機モーションを再生する",
        [idle](Character& actor, const ActionRequest&) {
            actor.PlayAnimation(idle);
            return true;
        }};
}

} // namespace toy::kit::runtime
