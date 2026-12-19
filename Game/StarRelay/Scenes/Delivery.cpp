#include "SceneChecks.h"
#include "KitCharacter/NPCRegistry.h"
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

class Welcome final : public IBehavior
{
public:
    Welcome(const std::filesystem::path& assets, int idle)
        : mScript(NPCScriptPath(assets, WelcomeScript), WelcomeAPI()), mIdle(idle) {}

    std::string PrepareEnter() override { return mScript.PrepareEnter(); }

    void OnEnter(AgentContext& ctx) override
    {
        auto& body = ctx.Body();
        body.PlayAnimation(mIdle);
        mSeconds = 0;
        if (!mScript.IsReady()) mScript.OnStart(body);
        const auto result = mScript.Notify("onWelcome");
        if (!result || !result->proceed) return;
        if (const auto* request = std::any_cast<WelcomeRequest>(&result->game)) mSeconds = request->seconds;
    }

    void OnUpdate(Prefab& body, float) override
    {
        const auto* ctx = StateContext();
        if (!ctx || ctx->Elapsed() >= mSeconds) return;
        if (const auto* target = ctx->Target()) FaceTowardPointXZ(body, target->GetPosition());
    }

private:
    LuaBehavior mScript;
    int mIdle;
    float mSeconds = 0;
};

// Designer だけを起動した場合も、キャラクターを読む前に登録する。
const bool registered = [] {
    auto& registry = CharacterStateRegistry::ForGame("StarRelay", CharacterRole::NPC);
    registry.behaviors.Add("StarRelay.Welcome", {"星の配達人を出迎える。追跡時間は Welcome.lua で指定", {}, {"idle"},
        [](const CharacterData& c, const auto&, const auto& assets) {
            return std::make_unique<Welcome>(assets, c.motions.idle);
        }});
    registry.conditions.Add("StarRelay.InDeliveryRange", {"星を渡せる距離に配達人がいる", {}, [](const auto&) {
        return [](const AgentContext& ctx) {
            const auto* target = ctx.Target();
            return target && NearXZ(ctx.Body().GetPosition(), target->GetPosition(), DeliveryRadius);
        };
    }});
    WelcomeAPI().Publish("StarRelay");
    return true;
}();
} // namespace
} // namespace game_entry::StarRelay
