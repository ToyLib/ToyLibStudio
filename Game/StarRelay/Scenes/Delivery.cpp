#include "SceneChecks.h"
#include "RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/StateMachinePresets.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelay {
namespace {
using namespace toy::kit;
using namespace toy::kit::character;

// シーンが提供するサービスの名前だけを登録する。
class MagnetAction final : public toy::kit::ServiceAction
{
    std::string Id() const override { return "StarRelay.Magnet"; }
    std::string Description() const override { return "磁石と無敵を発動する"; }
    bool PlayerOnly() const override { return true; }
    std::string Service() const override { return "StarRelay.Pulse"; }
};

// 配達中の入力を移動、ジャンプ、磁石のアクション要求に変換する。
class CourierBehavior final : public toy::kit::Behavior
{
    std::string Id() const override { return "StarRelay.Courier"; }
    std::vector<std::string> RequiredActions() const override
    {
        return {"ToyKit.Move", "ToyKit.Jump", "StarRelay.Magnet"};
    }

    void Input(runtime::BehaviorContext& ctx, const toy::InputState& input) override
    {
        ctx.Request("ToyKit.Move", &input);
        if (input.Pressed(toy::Button::A))
        {
            ctx.Request("ToyKit.Jump");
        }
        if (input.Pressed(toy::Button::Y))
        {
            ctx.Request("StarRelay.Magnet");
        }
    }
};

// 待機中のキャラクターが相手の方を向く時間を状態への入場時に決める。
class WelcomeBehavior final : public toy::kit::Behavior
{
    std::string Id() const override { return "StarRelay.Welcome"; }
    std::vector<std::string> RequiredActions() const override { return {"ToyKit.Idle", "ToyKit.FaceTarget"}; }
    character::BehaviorArgs Defaults() const override { return {{"watchScale", 1.f}}; }

    float duration = 0;
    void Lifecycle(runtime::BehaviorContext& ctx, runtime::Phase phase) override
    {
        if (phase != runtime::Phase::Enter)
        {
            return;
        }
        ctx.Request("ToyKit.Idle");
        duration = 1.5f * ctx.Param("watchScale");
    }

    void Tick(runtime::BehaviorContext& ctx, float) override
    {
        if (ctx.Elapsed() < duration)
        {
            ctx.Request("ToyKit.FaceTarget");
        }
    }
};

// Toby は配達中ずっと Field でプレイヤー入力を受け取る。
class CourierStateMachine final : public StateMachinePreset
{
    void Define() override
    {
        InitialState("Field");
        State("Field").Behavior<CourierBehavior>();
    }
};

} // namespace

void Delivery::RegisterActions()
{
    Action<MagnetAction>();
}

void Delivery::RegisterBehaviors()
{
    Behavior<CourierBehavior>();
    Behavior<WelcomeBehavior>();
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

void Delivery::RegisterStates()
{
    StateMachine<CourierStateMachine>("Courier").AssignTo("Toby");
}
} // namespace game_entry::StarRelay
