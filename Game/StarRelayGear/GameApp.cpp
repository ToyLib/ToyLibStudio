#include "Entry.h"
#include "Scenes/RunScene.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelayGear {
namespace {
using namespace toy::kit;

// GameFlow.json が開始シーンを選び、Scenes/RunScene.h が配置と HUD をゲームの処理に結び付けます。
// 主人公の入力は KitGear/Scripts/Behaviors/Courier.lua、磁石の設定は KitGear/Characters/Toby.json で確認できます。
// 状態と切り替え条件の組み合わせは KitGear/StateGraphs/Receptionist.json で確認できます。
class Delivery final : public CharacterModule
{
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
