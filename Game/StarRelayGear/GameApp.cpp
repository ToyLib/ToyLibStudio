#include "Entry.h"
#include "../StarRelay/Scenes/RelayScene.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelayGear {
namespace {
using namespace toy::kit;
using StarRelay::DeliveryRadius;

// Layout、登場人物、環境、音声、HUD、フェーズは KitGear から自動で読み込む。
class RunScene final : public StarRelay::RelayScene
{
    void OnAllStarsCollected() override
    {
        EmitSignal("StarRelayGear.AllStarsCollected");
    }
};

// シーンが提供するサービスの名前だけを登録する。
class MagnetAction final : public toy::kit::ServiceAction
{
    std::string Id() const override { return "StarRelayGear.Magnet"; }
    std::string Description() const override { return "磁石と無敵を発動する"; }
    bool PlayerOnly() const override { return true; }
    std::string Service() const override { return "StarRelay.Pulse"; }
};

// Lua と StateGraph から呼ぶ、作品固有の操作と距離条件。
class Delivery final : public CharacterModule
{
    void RegisterActions() override { Action<MagnetAction>(); }

    void RegisterConditions() override
    {
        Condition("StarRelayGear.InDeliveryRange", [](const runtime::Observation& info) {
            return info.target && info.target->IsActive() &&
                   NearXZ(info.body.GetPosition(), info.target->GetPosition(), DeliveryRadius);
        });
        Condition("StarRelayGear.LeftDeliveryRange", [](const runtime::Observation& info) {
            return !info.target || !info.target->IsActive() ||
                   !NearXZ(info.body.GetPosition(), info.target->GetPosition(), 4.f);
        });
    }
};
} // namespace

Application::Application() : GameApplication("StarRelayGear", DisplayName, ProjectMount)
{
    Register<Delivery>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    flow.RegisterScene<RunScene>();
    flow.EnablePauseMenu({.restart = true});
    return {}; // KitGear/GameFlow.json で開始シーンを選ぶ。
}
} // namespace game_entry::StarRelayGear
