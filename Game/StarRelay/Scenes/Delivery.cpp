#include "SceneChecks.h"
#include "RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/MovementUtil.h"
#include "KitScript/LuaBehavior.h"
#include <cmath>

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

struct WelcomeRequest
{
    float seconds = 0;
};

// 登録時にも個体の生成時にも同じ定義を使う。シーンや HUD は保持しない。
LuaAPIRegistry WelcomeAPI()
{
    using Callback = LuaAPIRegistry::Callback;
    LuaAPIRegistry api;
    api.Event("onWelcome", "onWelcome(self)", "師匠が出迎えの状態に入ったとき。Welcome.lua で定義する。",
              "function onWelcome(self)\n    self.game:watchCourier(1.5)\nend", Callback::Notify);
    api.Add("watchCourier", {"seconds"}, "指定した秒数だけ星の配達人を目で追う。0 で追跡なし。",
            "onWelcome", "self.game:watchCourier(1.5)", [](LuaContext& ctx, float seconds) {
                if (!std::isfinite(seconds) || seconds < 0) throw std::invalid_argument("Invalid watch duration");
                ctx.Response<WelcomeRequest>().seconds = seconds;
            }, Callback::Notify);
    return api;
}

class WelcomeBehavior final : public runtime::Behavior
{
public:
    WelcomeBehavior(const std::filesystem::path& assets, float scale)
        : script(assets / WelcomeScript, WelcomeAPI()), watchScale(scale) {}

    std::string PrepareEnter() override { return script.PrepareEnter(); }

    void Lifecycle(runtime::BehaviorContext& ctx, runtime::Phase phase) override
    {
        if (phase != runtime::Phase::Enter) return;
        ctx.Request("ToyKit.Idle");
        seconds = 0;
        if (!script.IsReady()) script.OnStart(ctx.body);
        const auto result = script.Notify("onWelcome");
        if (!result || !result->proceed) return;
        if (const auto* request = std::any_cast<WelcomeRequest>(&result->game)) seconds = request->seconds;
    }

    void Tick(runtime::BehaviorContext& ctx, float) override
    {
        if (ctx.elapsed < seconds * watchScale) ctx.Request("ToyKit.FaceTarget");
    }
private:
    LuaBehavior script;
    float watchScale;
    float seconds = 0;
};

const bool published = [] {
    runtime::CharacterRegistry::Publish("StarRelay", RegisterDelivery);
    WelcomeAPI().Publish("StarRelay"); return true; }();
} // namespace

void RegisterDelivery(toy::kit::runtime::CharacterRegistry& registry, const std::filesystem::path& assets)
{
    registry.actions.emplace("StarRelay.Magnet", [](Character&, const runtime::ActionRequest&) { return false; });
    registry.behaviors.emplace("StarRelay.Courier", runtime::CharacterRegistry::BehaviorSpec{
        {"ToyKit.Move", "ToyKit.Jump", "StarRelay.Magnet"}, [](const auto&) { return std::make_unique<CourierBehavior>(); }});
    registry.behaviors.emplace("StarRelay.Welcome", runtime::CharacterRegistry::BehaviorSpec{
        {"ToyKit.Idle", "ToyKit.FaceTarget"}, [assets](const auto& args) {
            return std::make_unique<WelcomeBehavior>(assets, args.contains("watchScale") ? args.at("watchScale") : 1.f);
        }, WelcomeScript, {{"watchScale", 1.f}}});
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
