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
    explicit WelcomeBehavior(const std::filesystem::path& assets)
        : script(assets / WelcomeScript, WelcomeAPI()) {}

    std::string PrepareEnter() override { return script.PrepareEnter(); }

    void Lifecycle(runtime::Context& ctx, runtime::Phase phase) override
    {
        if (phase != runtime::Phase::Enter) return;
        ctx.Request("ToyKit.Idle");
        seconds = 0;
        if (!script.IsReady()) script.OnStart(ctx.body);
        const auto result = script.Notify("onWelcome");
        if (!result || !result->proceed) return;
        if (const auto* request = std::any_cast<WelcomeRequest>(&result->game)) seconds = request->seconds;
    }

    void Tick(runtime::Context& ctx, float) override
    {
        if (ctx.elapsed < seconds) ctx.Request("ToyKit.FaceTarget");
    }
private:
    LuaBehavior script;
    float seconds = 0;
};

const bool published = [] { WelcomeAPI().Publish("StarRelay"); return true; }();
} // namespace

void RegisterDelivery(toy::kit::runtime::Registry& registry, const std::filesystem::path& assets)
{
    registry.behaviors.emplace("StarRelay.Welcome", runtime::Registry::Entry{
        {"ToyKit.Idle", "ToyKit.FaceTarget"}, [assets] { return std::make_unique<WelcomeBehavior>(assets); }});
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
