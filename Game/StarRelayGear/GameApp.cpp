#include "Entry.h"
#include "../StarRelay/Scenes/RelayScene.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelayGear {
namespace {
using namespace toy::kit;
using StarRelay::DeliveryRadius;

// Gear 版の読み方
// 星の位置は KitGear/Scenes/Run/Layout.json の Stars、主人公の操作は KitGear/Scripts/Behaviors/Courier.lua にあります。
// 星の回収や時間切れの判定は、C++ 版と同じ ../StarRelay/Scenes/RelayScene.h を使います。
class RunScene final : public StarRelay::RelayScene
{
    void OnAllStarsCollected() override
    {
        // 最後の星を拾うと、共通の UpdateStars からここに来ます。
        // KitGear/Scenes/Run/Phases.json がこの通知で Collect から Deliver に進み、師匠を登場させます。
        EmitSignal("StarRelayGear.AllStarsCollected");
    }
};

// Courier.lua が要求する操作名は Id()、実際に磁石を動かす共通処理の名前は Service() に書きます。
class MagnetAction final : public toy::kit::ServiceAction
{
    std::string Id() const override { return "StarRelayGear.Magnet"; }
    std::string Description() const override { return "磁石と無敵を発動する"; }
    bool PlayerOnly() const override { return true; }
    std::string Service() const override { return "StarRelay.Pulse"; }
};

// 状態と切り替え条件の組み合わせは KitGear/StateGraphs/Receptionist.json で確認できます。
class Delivery final : public CharacterModule
{
    void RegisterActions() override { Action<MagnetAction>(); }

    void RegisterConditions() override
    {
        // body は師匠、target は主人公です。NearXZ は高さを無視して地面の上での距離を調べます。
        // 出迎えは 3.5 以内で始め、4 を超えると終えます。境目で待機と出迎えを繰り返さないためです。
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
    return {}; // 開始シーンの指定を KitGear/GameFlow.json の initial に任せます。
}
} // namespace game_entry::StarRelayGear
