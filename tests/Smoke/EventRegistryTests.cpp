#include "KitCore/GameFlow.h"
#include "KitEvent/EventRegistry.h"
#include "KitEvent/StandardEvents.h"
#include "TestSupport.h"
#include <limits>

using namespace toy::kit;

static bool Rejects(auto operation)
{
    try { operation(); }
    catch (const std::invalid_argument&) { return true; }
    return false;
}

void EventDelivery()
{
    GameFlow flow(nullptr);
    auto& bus = flow.GetEventBus();
    flow.GetEventRegistry().Register({"Test.Tick"});
    std::string trace;
    Connection next;
    auto first = bus.ConnectSlot("Test.Tick", [&](const Event& e) {
        trace += 'A';
        if (trace.size() == 1)
        {
            next.Disconnect();
            bus.EmitSignal(e);
            bus.Dispatch();
        }
    });
    next = bus.ConnectSlot("Test.Tick", [&](auto&) { trace += 'B'; });
    auto last = bus.ConnectSlot("Test.Tick", [&](auto&) { trace += 'C'; });
    { auto temporary = bus.ConnectSlot("Test.Tick", [](auto&) { CHECK(false); }); }
    bus.EmitSignal("Test.Tick");
    bus.Dispatch();
    CHECK(trace == "AC");
    bus.Dispatch();
    CHECK(trace == "ACAC");
    CHECK(!next.Connected());
    CHECK(Rejects([&] { bus.EmitSignal("Test.Unknown"); }));
    CHECK(Rejects([&] { bus.EmitSignal(Event{.name = "Character.Died"}); }));

    auto actor = bus.ConnectActor(42, [&](auto&) { trace += 'X'; });
    auto other = bus.ConnectActor(43, [&](auto&) { trace += 'Y'; });
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Target, .targetId=42});
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Broadcast});
    actor = bus.ConnectActor(42, [&](auto&) { trace += 'Z'; });
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Self, .source={.instanceId=42}});
    bus.Dispatch();
    CHECK(trace == "ACACYZ");

    auto phase = bus.ConnectSlot("Test.Tick", [&](auto&) { trace += 'P'; bus.EndPhase(); }, EventScope::Phase);
    auto game = bus.ConnectSlot("Test.Tick", [&](auto&) { trace += 'G'; }, EventScope::Game);
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Phase});
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Phase});
    bus.Dispatch();
    CHECK(trace == "ACACYZP" && !phase.Connected());
    bus.EmitSignal("Test.Tick");
    bus.EmitSignal({.name="Test.Tick", .scope=EventScope::Game});
    bus.EndScene();
    CHECK(!actor.Connected() && !first.Connected() && game.Connected());
    auto replacement = bus.ConnectSlot("Test.Tick", [](auto&) { CHECK(false); });
    bus.Dispatch();
    CHECK(trace == "ACACYZPG");
}

int main()
{
    EventDelivery();
    GameFlow flow(nullptr);
    auto& registry = flow.GetEventRegistry();
    CHECK(registry.Definitions().size() == StandardEvents().size());
    for (const auto& desc : StandardEvents())
    {
        CHECK(!desc.description.empty());
        CHECK(registry.Get(desc.name).name == desc.name);
    }
    auto death = registry.Make(Events::Character::Died, {{"role", "Enemy"}});
    registry.Validate(death);
    CHECK(death.scope == EventScope::Scene);
    CHECK(registry.Make(Events::Scene::Exited, {{"sceneId","Field"}}).scope == EventScope::Game);
    CHECK(registry.Make(Events::Item::Collected, {{"itemId","Star"}}).payload.size() == 1);
    CHECK(Rejects([&] { registry.Make("Unknown.Event"); }));
    CHECK(Rejects([&] { registry.Make(Events::Character::Died); }));
    CHECK(Rejects([&] { registry.Make(Events::Character::Died, {{"role","Monster"}}); }));
    CHECK(Rejects([&] { registry.Make(Events::Character::Died, {{"role","NPC"},{"typo",true}}); }));
    const auto& damage = registry.Get(Events::Character::Damaged);
    damage.ValidateConditions({{"role","Enemy"}});
    CHECK(Rejects([&] { damage.ValidateConditions({{"amount",false}}); }));
    CHECK(Rejects([&] { damage.ValidateConditions({{"missing",1}}); }));
    for (auto id : {"", "Ready", "A.", ".B", "A.B.C", "a.B", "A.b", "A.B C", "A_B.C", "Scene.Custom", "Timer.Custom"})
        CHECK(Rejects([&] { registry.Register({.name = id}); }));

    using Type = EventFieldType;
    EventDesc custom{"StarRelay.StarsDelivered", "星を渡した", EventScope::Phase,
                     {{"count",Type::Integer}, {"time",Type::Number}, {"bonus",Type::Boolean,false}}};
    auto invalid = custom;
    invalid.fields.push_back(custom.fields.front());
    CHECK(Rejects([&] { registry.Register(invalid); }));
    registry.Register(custom);
    CHECK(Rejects([&] { registry.Register(custom); }));
    const GameFlow other(nullptr);
    CHECK(!other.GetEventRegistry().Find(custom.name));
    auto event = registry.Make(custom.name, {{"count",5},{"time",2.5},{"bonus",true}});
    CHECK(event.scope == EventScope::Phase);
    registry.Validate(event);
    event.scope = EventScope::Target;
    CHECK(Rejects([&] { registry.Validate(event); }));
    event.targetId = 7;
    registry.Validate(event);
    event.scope = EventScope::Self;
    event.targetId = 0;
    CHECK(Rejects([&] { registry.Validate(event); }));
    event.source.instanceId = 42;
    registry.Validate(event);
    event.payload["time"] = std::numeric_limits<double>::infinity();
    CHECK(Rejects([&] { registry.Validate(event); }));
}
