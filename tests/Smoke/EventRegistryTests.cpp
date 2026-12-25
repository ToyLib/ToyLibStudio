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

int main()
{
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
