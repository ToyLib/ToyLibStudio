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

const bool published = [] {
    runtime::CharacterRegistry::Publish("StarRelay", RegisterDelivery);
    return true;
}();
} // namespace

void RegisterDelivery(toy::kit::runtime::CharacterRegistry& registry, const std::filesystem::path&)
{
    registry.RegisterAction({"StarRelay.Magnet", "磁石と無敵を発動する", {}, true, false, "StarRelay.Pulse"});
    registry.behaviors.emplace("StarRelay.Courier", runtime::CharacterRegistry::BehaviorSpec{
        {"ToyKit.Move", "ToyKit.Jump", "StarRelay.Magnet"}, [](const auto&) { return std::make_unique<CourierBehavior>(); }});
    registry.behaviors.emplace("StarRelay.Welcome", runtime::CharacterRegistry::BehaviorSpec{
        {"ToyKit.Idle", "ToyKit.FaceTarget"}, [](const auto&) {
            return std::make_unique<WelcomeBehavior>();
        }, {}, {{"watchScale", 1.f}}});
    registry.conditions.emplace("StarRelay.InDeliveryRange", [](const runtime::Observation& info) {
        return info.target && info.target->IsActive() &&
               NearXZ(info.body.GetPosition(), info.target->GetPosition(), DeliveryRadius);
    });
    registry.conditions.emplace("StarRelay.LeftDeliveryRange", [](const runtime::Observation& info) {
        return !info.target || !info.target->IsActive() ||
               !NearXZ(info.body.GetPosition(), info.target->GetPosition(), 4.f);
    });
}
} // namespace game_entry::StarRelay
