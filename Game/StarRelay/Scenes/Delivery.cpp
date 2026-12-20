#include "SceneChecks.h"
#include "RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelay {
namespace {
using namespace toy::kit;
using namespace toy::kit::character;

class CourierBehavior final : public runtime::Behavior
{
    void Input(runtime::BehaviorContext& ctx, const toy::InputState& input) override
    {
        ctx.Request("ToyKit.Move", &input);
        if (input.Pressed(toy::Button::A)) ctx.Request("ToyKit.Jump");
        if (input.Pressed(toy::Button::Y)) ctx.Request("StarRelay.Magnet");
    }
};

class WelcomeBehavior final : public runtime::Behavior
{
    float duration = 0;
    void Lifecycle(runtime::BehaviorContext& ctx, runtime::Phase phase) override
    {
        if (phase != runtime::Phase::Enter) return;
        ctx.Request("ToyKit.Idle");
        duration = 1.5f * ctx.Param("watchScale");
    }

    void Tick(runtime::BehaviorContext& ctx, float) override
    {
        if (ctx.Elapsed() < duration) ctx.Request("ToyKit.FaceTarget");
    }
};

} // namespace

void Delivery::RegisterActions()
{
    Action({"StarRelay.Magnet", "磁石と無敵を発動する", {}, true, false, "StarRelay.Pulse"});
}

void Delivery::RegisterBehaviors()
{
    Behavior<CourierBehavior>("StarRelay.Courier", {"ToyKit.Move", "ToyKit.Jump", "StarRelay.Magnet"});
    Behavior<WelcomeBehavior>("StarRelay.Welcome", {"ToyKit.Idle", "ToyKit.FaceTarget"}, {{"watchScale", 1.f}});
}

void Delivery::RegisterConditions()
{
    Condition("StarRelay.InDeliveryRange", [](const runtime::Observation& info) {
        return info.target && info.target->IsActive() &&
               NearXZ(info.body.GetPosition(), info.target->GetPosition(), DeliveryRadius);
    });
    Condition("StarRelay.LeftDeliveryRange", [](const runtime::Observation& info) {
        return !info.target || !info.target->IsActive() ||
               !NearXZ(info.body.GetPosition(), info.target->GetPosition(), 4.f);
    });
}
} // namespace game_entry::StarRelay
