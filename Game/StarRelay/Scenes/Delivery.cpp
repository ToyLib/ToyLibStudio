#include "SceneChecks.h"
#include "RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "KitGameplay/MovementUtil.h"

namespace game_entry::StarRelay {
namespace {
using namespace toy::kit;
using namespace toy::kit::character;

// Y ボタンから磁石までの流れは CourierBehavior::Input → MagnetAction → RelayScene::ConfigureRuntime です。
// Service() が返す名前で、シーンに登録した磁石の処理を呼び出します。
class MagnetAction final : public toy::kit::ServiceAction
{
    std::string Id() const override { return "StarRelay.Magnet"; }
    std::string Description() const override { return "磁石と無敵を発動する"; }
    bool PlayerOnly() const override { return true; }
    std::string Service() const override { return "StarRelay.Pulse"; }
};

// Behavior は「いつ何をするか」を決め、Action は移動やジャンプなどの動作を実行します。
class CourierBehavior final : public toy::kit::Behavior
{
    std::string Id() const override { return "StarRelay.Courier"; }
    std::vector<std::string> RequiredActions() const override
    {
        return {"ToyKit.Move", "ToyKit.Jump", "StarRelay.Magnet"};
    }

    void Input(runtime::BehaviorContext& ctx, const toy::InputState& input) override
    {
        // 移動には方向を含む入力を毎回渡します。ジャンプと磁石はボタンを押した瞬間だけ要求します。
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

// 師匠が Greeting に切り替わると、Enter で一度だけ注視時間を決めます。
// その後の Tick では、状態が始まってからの経過秒数と比べます。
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

// 巡回を選んだ場合の動きです。前半は配置地点から離れ、後半は同じ地点に戻ります。
class PatrolBehavior final : public toy::kit::Behavior
{
    std::string Id() const override { return "StarRelay.Patrol"; }
    std::vector<std::string> RequiredActions() const override { return {"ToyKit.WalkToOffset"}; }
    character::BehaviorArgs Defaults() const override
    {
        return {{"delay", 4.f}, {"distance", 2.f}, {"speed", 2.f}};
    }

    void Tick(runtime::BehaviorContext& ctx, float) override
    {
        const float x = ctx.Elapsed() < ctx.Param("delay") * .5f ? ctx.Param("distance") : 0.f;
        ctx.Request("ToyKit.WalkToOffset", nullptr, {.x = x, .speed = ctx.Param("speed")});
    }
};

// Toby の状態は Field の 1 つだけです。星集め中も配達中も同じ入力処理を使います。
class CourierStateMachine final : public StateMachinePreset
{
    void Define() override
    {
        InitialState("Field");
        State("Field").Behavior<CourierBehavior>();
    }
};

// 通常は patrol が false なので、まず Waiting（待機）と Greeting（出迎え）だけを追ってみましょう。
// true の場合は巡回も加えます。接近と時間切れが重なったら、先に登録した出迎えを優先します。
template<bool patrol>
class ReceptionistStateMachine final : public StateMachinePreset
{
    void Define() override
    {
        InitialState("Waiting");
        State("Waiting").Behavior("ToyKit.Idle");
        if constexpr (patrol)
        {
            State("Waiting").Parameters({{"delay", 3.f}});
            State("Patrol").template Behavior<PatrolBehavior>().Parameters({{"delay", 4.f}});
        }
        State("Greeting").template Behavior<WelcomeBehavior>();

        // 「Waiting のとき、InDeliveryRange が成立したら Greeting に移る」と読みます。
        From("Waiting").On("StarRelay.InDeliveryRange", "Greeting");
        if constexpr (patrol)
        {
            From("Patrol").On("StarRelay.InDeliveryRange", "Greeting");
        }
        From("Greeting").On("StarRelay.LeftDeliveryRange", "Waiting");
        if constexpr (patrol)
        {
            From("Waiting").On("ToyKit.AfterDelay", "Patrol");
            From("Patrol").On("ToyKit.AfterDelay", "Waiting");
        }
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
    Behavior<PatrolBehavior>();
}

void Delivery::RegisterConditions()
{
    // 近づくときは 3.5 以内、離れるときは 4 を超えたら切り替えます。境目で状態が頻繁に変わるのを防ぎます。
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
    // AssignTo の引数は MakeToby と MakeMaster で決めた id です。巡回を試すには、.AssignTo("Master") を ReceptionistPatrol の行に移します。
    StateMachine<CourierStateMachine>("Courier").AssignTo("Toby");
    StateMachine<ReceptionistStateMachine<false>>("Receptionist").AssignTo("Master");
    StateMachine<ReceptionistStateMachine<true>>("ReceptionistPatrol");
}
} // namespace game_entry::StarRelay
