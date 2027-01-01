#include "ActionFactories.h"
#include "KitGameplay/MovementUtil.h"

namespace toy::kit::runtime {
namespace {

class ExitStageAction final : public ActionInstance
{
public:
    explicit ExitStageAction(int clip) : walk(clip) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        settings = request.State().exitStage;
        body.BeginStageExit(settings.fadeSec);
        if (!body.IsExiting())
        {
            return false;
        }

        // AwayFromCenter は開始時に方向を固定し、境界で進めない場合も時間で退場する。
        const auto direction = DirectionAwayFromPointXZ(body, body.StageCenter());
        destination = body.GetPosition() + direction * settings.distance;
        FaceDirectionXZ(body, direction);
        body.PlayAnimation(walk);
        return true;
    }

    ActionStatus Update(Character& body, float dt) override
    {
        if (!body.IsExiting())
        {
            return ActionStatus::Cancelled;
        }
        elapsed += dt;
        if (body.WalkToward(destination, settings.speed, dt) || elapsed >= settings.timeoutSec)
        {
            body.Despawn();
            return ActionStatus::Completed;
        }
        return ActionStatus::Running;
    }

private:
    int walk;
    character::ExitStageDesc settings;
    Vector3 destination;
    float elapsed{};
};

struct ExitStageBehavior final : Behavior
{
    void Tick(BehaviorContext& ctx, float) override { ctx.Request("ToyKit.ExitStage"); }
};

} // namespace

void RegisterExitStage(CharacterRegistry& registry, const CharacterDesc& data)
{
    ActionSpec spec{"ToyKit.ExitStage", "ステージ中心から外側へ歩いて退場する (AwayFromCenter)", {}};
    spec.policy = {{"Movement", "UpperBody"}, 2, false, false, false};
    spec.allowWhileBusy = true;
    spec.create = [clip = data.ResolveMotions().wander] { return std::make_unique<ExitStageAction>(clip); };
    registry.RegisterAction(std::move(spec));

    CharacterRegistry::BehaviorSpec behavior{{"ToyKit.ExitStage"},
        [](const auto&) { return std::make_unique<ExitStageBehavior>(); }};
    behavior.preset = true;
    behavior.parameterSchema = "ToyKit.ExitStage";
    behavior.description = "ステージ中心から外側へ歩いて退場する (AwayFromCenter)";
    const character::ExitStageDesc defaults;
    for (const auto& p : character::ExitStageParameters)
    {
        behavior.defaults[p.key] = defaults.*p.member;
        behavior.fields[p.key] = {p.label, "", p.min, p.max, .01f};
    }
    registry.behaviors.emplace("ToyKit.ExitStage", std::move(behavior));
}

} // namespace toy::kit::runtime
