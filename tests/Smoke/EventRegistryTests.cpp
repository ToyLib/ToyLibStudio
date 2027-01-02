#include "KitEvent/EventCatalog.h"
#include "KitCharacter/Behavior/BehaviorIndex.h"
#include <fstream>
#include "KitCore/Flow/FlowJson.h"
#include "KitScenario/ScenarioJson.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitScenario/Phase/PhaseController.h"
#include "../../Game/ProjectData.h"
#include "KitCore/Flow/GameFlow.h"
#include "KitCore/Flow/FlowProject.h"
#include "KitEvent/EventDocument.h"
#include "KitScenario/ScenarioPlayer.h"
#include <chrono>
#include <iostream>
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
    CHECK(Rejects([&] { bus.Registry().Register({"Attack.Custom"}); }));
    const EventEmissionDesc target{.event="Test.Tick",.scope=EventScope::Target};
    CHECK(Rejects([&] { bus.EmitSignal(target); }));
    CHECK(bus.Registry().Make(target,{},42).targetId == 42);
    CHECK(Rejects([&] { bus.EmitSignal({.event="Test.Tick",.scope=EventScope::Self}); }));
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
    bus.EmitSignal(target,{},42);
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

    // シーンの初期化中、Slot 登録前に発行された通知は初回配送に含まれる。
    replacement.Disconnect();
    bus.EmitSignal("Test.Tick");
    Connection late;
    auto initial = bus.ConnectSlot("Test.Tick", [&](auto&) {
        trace += 'I';
        if (!late.Connected()) late = bus.ConnectSlot("Test.Tick", [&](auto&) { trace += 'L'; });
    });
    bus.EmitSignal("Test.Tick");
    bus.Dispatch();
    CHECK(trace == "ACACYZPGII");
    bus.EmitSignal("Test.Tick");
    bus.Dispatch();
    CHECK(trace == "ACACYZPGIIIL");
}

void SceneSubscriptions()
{
    EventBus bus;
    const EventSource source{"Object/Peach", 42, {}, "Peach1"};
    const SceneSlotDesc placement{{"Item.Collected"}, {SourceKind::Placement, "Peach1"}};
    const SceneSlotDesc definition{{"Item.Collected"}, {SourceKind::Definition, "Object/Peach"}};
    CHECK(placement.Accepts(source, 1) && definition.Accepts(source, 1));
    CHECK(!placement.Accepts({"Peach1", 42}, 1));
    CHECK(!definition.Accepts({"Peach1", 42, {}, "Object/Peach"}, 1));
    const SceneSlotDesc own{{"Item.Collected", {{"itemId", "Star"}}, 2}, {SourceKind::Self}};
    auto emit = [&](uint64_t owner, const char* item = "Star") {
        bus.EmitSignal("Item.Collected", {{"itemId", item}}, {"Hero", owner});
    };
    int a = 0, b = 0, all = 0;
    auto hud = bus.ConnectSlot("Item.Collected", [&](auto&) { ++all; });
    emit(1);
    auto first = bus.ConnectSceneSlot(1, own, [&](auto&) { ++a; });
    auto second = bus.ConnectSceneSlot(2, own, [&](auto&) { ++b; });
    emit(1); emit(2); emit(2, "Other");
    bus.Dispatch();
    CHECK(!a && !b && all == 4);
    emit(1); emit(2); emit(1); emit(1);
    bus.Dispatch();
    CHECK(a == 2 && b == 1 && all == 8);
    emit(1);
    first = bus.ConnectSceneSlot(1, own, [&](auto&) { ++a; });
    emit(1);
    bus.Dispatch();
    CHECK(a == 2);
    CHECK(Rejects([&] { ValidateSceneSlots({own, own}); }));
    CHECK(Rejects([&] { ValidateSceneSlots({{{"Unknown.Event"}}}, &bus.Registry()); }));
    CHECK(Rejects([&] { ValidateSceneSlots({{{"Character.ExitRequested"}}}); }));
    CHECK(Rejects([&] { ValidateSceneSlots({{{"Item.Collected"}, {SourceKind::Self, "Hero"}}}); }));
    CHECK(Rejects([&] { auto invalid = bus.ConnectSceneSlot(0, own, [](auto&) {}); }));

    int calls = 0;
    auto echo = bus.ConnectSceneSlot(3, {{"Item.Collected"}, {SourceKind::Definition, "Hero"}}, [&](const Event& event) {
        ++calls;
        bus.EmitSignal(event);
        bus.Dispatch();
    });
    emit(2);
    bus.Dispatch();
    CHECK(calls == 1);
    bus.Dispatch();
    bus.Dispatch();
    CHECK(calls == 1 && all == 12);
    bus.EndScene();
    CHECK(!echo.Connected() && !first.Connected() && !second.Connected());

    // 再現可能な計測条件。マシン依存の時間は合否に使わない。
    std::vector<Connection> slots;
    for (uint64_t id = 1; id <= 64; ++id)
        slots.push_back(bus.ConnectSceneSlot(id, {{"Item.Collected"}}, [&](auto&) { ++calls; }));
    for (int i = 0; i < 1000; ++i) emit(1);
    const auto start = std::chrono::steady_clock::now();
    bus.Dispatch();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    CHECK(calls == 64001);
    std::cout << "Scene dispatch 1000 events x 64 slots: "
              << std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count() << " us\n";
}

void EventDocuments()
{
    for (auto name : EventScopeNames) CHECK(std::string_view(ToString(ParseEventScope(name))) == name);
    for (auto name : EventFieldTypeNames) CHECK(std::string_view(ToString(ParseEventFieldType(name))) == name);
    CHECK(Rejects([] { ParseEventScope("Invalid"); }));
    CHECK(Rejects([] { ParseEventFieldType("Invalid"); }));
    EventBus unaddressed;
    CHECK(Rejects([&] { unaddressed.EmitSignal("Character.Greeted"); }));
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("KitEvents_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(game));
    struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); } } cleanup{game};
    const auto file = game / "KitGear/Events.json";
    CHECK(!ProjectEvents(game_entry::ProjectData(game)).Find("Trial.Finished"));
    auto document = ParseEvents(R"({"events":[
        {"name":"Trial.Finished","description":"終了","fields":[
            {"name":"stars","type":"Integer"},
            {"name":"time","type":"Number"},
            {"name":"bonus","type":"Boolean","required":false},
            {"name":"grade","type":"String","choices":["A","B"]}]},
        {"name":"Trial.Ready","scope":"Phase"}]})");
    CHECK(ParseEvents(EventsJson(document)) == document);
    using Op = ProgressUpdate::Operation;
    document.progressKeys = {
        {"Regions", "浄化済み地域数", {
            {{"Trial.Finished", {{"grade", "A"}}}, Op::Add, 2},
            {{"Trial.Finished"}, Op::Add, 1},
            {{"Scenario.Finished", {{"eventID", "Reset"}}}, Op::Set, 0}}},
        {"Joined", "仲間に加入", {{{"Trial.Finished"}, Op::Set, 1}}}
    };
    auto invalidUpdates = document;
    invalidUpdates.progressKeys[0].updates.push_back({{"Trial.Finished"}});
    CHECK(Rejects([&] { invalidUpdates.Build(); }));
    invalidUpdates.progressKeys[0].updates.back().when.event = "Trial.Missing";
    CHECK(Rejects([&] { invalidUpdates.Build(); }));
    CHECK(Rejects([] { ParseEvents(R"({"events":[],"progressKeys":[{"key":"A","label":"A",
        "updates":[{"event":"Character.Died","operation":"Add","value":1.5}]}]})"); }));
    {
        PhaseController controller;
        const auto registry = document.Build();
        controller.Start(ParsePhases(R"({"initial":"Run","phases":{"Run":{"type":"Gameplay"}}})"), "Run", registry.ProgressUpdates());
        const Event completed{.name = "Trial.Finished", .payload = {{"grade", "A"}}};
        controller.HandleEvent(completed, false);
        CHECK(!controller.ProgressValue("Regions"));
        controller.HandleEvent(completed);
        CHECK(controller.ProgressValue("Regions") == 2 && controller.ProgressValue("Joined") == 1);
        controller.HandleEvent({.name = "Trial.Finished", .payload = {{"grade", "B"}}});
        CHECK(controller.ProgressValue("Regions") == 3);
        controller.HandleEvent({.name = "Scenario.Finished", .payload = {{"eventID", "Other"}}});
        CHECK(controller.ProgressValue("Regions") == 3);
        controller.HandleEvent({.name = "Scenario.Finished", .payload = {{"eventID", "Reset"}}});
        CHECK(controller.ProgressValue("Regions") == 0);
        controller.SetProgressValue("Regions", std::numeric_limits<int>::max());
        controller.HandleEvent(completed);
        CHECK(controller.ProgressValue("Regions") == std::numeric_limits<int>::max());
    }
    CHECK(ParseEvents(EventsJson(document)) == document);
    CHECK(Rejects([&] { document.Build().RegisterProgressKey("Regions", "重複"); }));
    CHECK(Rejects([&] { document.Build().RegisterProgressKey("", "空のキー"); }));
    CHECK(Rejects([&] { document.Build().RegisterProgressKey("Empty", " "); }));
    EventFile draft;
    draft.Open(file);
    draft.data = document;
    CHECK(draft.Dirty());
    draft.Save(game_entry::ProjectData(game));
    CHECK(!draft.Dirty() && ReadEvents(file) == document);
    draft.Save(game_entry::ProjectData(game));
    CHECK(!fs::exists(file.string() + ".bak01"));
    {
        const auto paths = game_entry::ProjectData(game);
        std::ofstream(game / "Trial.cpp") << R"(EmitSignal("Trial.Ready");)";
        EventCatalog catalog(paths);
        catalog.Open();
        CHECK(catalog.Registry().ProgressKeys().at("Regions") == "浄化済み地域数");
        catalog.Definitions().pop_back();
        CHECK(Rejects([&] { catalog.Save(); }));
        CHECK(catalog.Dirty() && catalog.Registry().Find("Trial.Ready"));
        CHECK(ReadEvents(file) == document);
        CHECK(std::ranges::any_of(catalog.references, [](const auto& reference)
        {
            return reference.name == "Trial.Ready" && reference.line == 1;
        }));

        runtime::BehaviorIndex index;
        runtime::StateGraph graph{"TrialGraph", "Idle", {{"Idle", "Test.Idle"}}, {}};
        index.Save(paths, catalog.Registry(), graph, false);
        const auto original = graph;
        graph.states.front().behavior = "Test.Other";
        bool rejected{};
        try
        {
            index.Save(paths, catalog.Registry(), graph, false);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        CHECK(rejected);
        CHECK(runtime::BehaviorProject(paths).Scan().definitions.at(graph.id) == original);
    }
    EventFile concurrent;
    concurrent.Open(file);
    draft.data.events.front().description = "変更";
    draft.Save(game_entry::ProjectData(game));
    CHECK(fs::exists(file.string() + ".bak01"));
    concurrent.data.events.clear();
    CHECK(Rejects([&] { concurrent.data.Validate(); }));
    concurrent.data.progressKeys.clear();
    try { concurrent.Save(game_entry::ProjectData(game)); CHECK(false); } catch (const std::runtime_error&) {}
    CHECK(concurrent.Dirty() && ReadEvents(file) == draft.data);

    EventBus bus;
    bus.Registry() = ProjectEvents(game_entry::ProjectData(game));
    CHECK(bus.Registry().Make("Trial.Ready").scope == EventScope::Phase);
    CHECK(bus.Registry().ProgressKeys().at("Joined") == "仲間に加入");
    EventRegistry conflict;
    conflict.Register({"Trial.Ready"});
    CHECK(Rejects([&] { document.Build(conflict); }));
    CHECK(!conflict.Find("Trial.Finished"));

    const auto scenario = ParseScenarioDocument(R"({"eventID":"Result","start":"a","nodes":[
        {"id":"a","text":"Done","event":"Trial.Finished",
         "payload":{"stars":5,"time":3.0,"bonus":true,"grade":"A"}}]})");
    CHECK(ParseScenarioDocument(ScenarioJson(scenario)) == scenario);
    auto flow = FlowDefinition{};
    flow.initial = "Play";
    flow.scenes["Play"].routes.push_back({{"Trial.Finished",{{"grade","A"}},2},"Play"});
    ValidateEventReferences(bus.Registry(), flow);
    auto refs = CollectEventReferences(flow);
    CHECK(refs.size() == 1 && refs.front().count == 2 && !refs.front().IsSignal());
    refs.front().count = 0;
    CHECK(!refs.front().Issue(bus.Registry()).empty());
    auto signals = CollectEventReferences(scenario.Build());
    CHECK(MatchesReference(signals.front(),scenario.Build()));
    CHECK(signals.size() == 1 && signals.front().IsSignal() && signals.front().Issue(bus.Registry()).empty());
    FlowDocument numeric;
    numeric.AddScene("Play",0,0);
    numeric.scenes.at("Play").routes = flow.scenes.at("Play").routes;
    CHECK(CollectEventReferences(numeric) == CollectEventReferences(flow));
    numeric.Validate(&bus.Registry());
    auto inProgress = numeric;
    inProgress.scenes.at("Play").routes.emplace_back();
    CHECK(MatchesReference(CollectEventReferences(flow).front(),inProgress));
    numeric.scenes.at("Play").routes.front().when.filter = {{"time",3}};
    CHECK(Rejects([&] { numeric.Validate(&bus.Registry()); }));
    CHECK(Rejects([&] { numeric.Build().Validate(&bus.Registry()); }));
    CHECK(ParseFlowDocument(FlowJson(numeric)) == numeric);
    const auto path = game / "KitGear/GameFlow.json";
    toy::kit::SaveFlow(game_entry::ProjectData(game), numeric, nullptr);
    auto updated = numeric;
    updated.scenes.at("Play").routes.front().when.filter["time"] = 3.0;
    toy::kit::SaveFlow(game_entry::ProjectData(game), updated, &numeric);
    CHECK(toy::kit::ReadFlow(path) == updated.Build());
    try { toy::kit::SaveFlow(game_entry::ProjectData(game), numeric, &numeric); CHECK(false); } catch (const std::runtime_error&) {}
    CHECK(Rejects([&] { ValidateEventReferences(EventRegistry{}, flow); }));
    auto phases = ParsePhases(R"({"initial":"A","phases":{"A":{"type":"Gameplay","transitions":[
        {"event":"Trial.Finished","filter":{"stars":5,"time":3.0},"next":"A"}]}}})");
    ValidateEventReferences(bus.Registry(), phases);
    CHECK(refs.front().use == EventUse::SceneTransition);
    CHECK(CollectEventReferences(phases).front().use == EventUse::PhaseTransition);
    for (auto scope : {EventScope::Game,EventScope::Scene,EventScope::Phase,EventScope::Self,
                       EventScope::Target,EventScope::Broadcast})
    {
        const bool actor = scope == EventScope::Self || scope == EventScope::Target || scope == EventScope::Broadcast;
        CHECK(ScopeMismatch(EventUse::SceneTransition,scope) == (actor || scope == EventScope::Phase));
        CHECK(ScopeMismatch(EventUse::PhaseTransition,scope) == actor);
        CHECK(!ScopeMismatch(EventUse::Slot,scope));
    }
    auto overrideFlow = flow;
    overrideFlow.scenes.at("Play").routes.front().when = {"Trial.Ready"};
    ValidateEventReferences(bus.Registry(),overrideFlow);
    auto ready = bus.Registry().Make("Trial.Ready");
    CHECK(ScopeMismatch(EventUse::SceneTransition,ready.scope));
    ready.scope = EventScope::Scene;
    CHECK(!ScopeMismatch(EventUse::SceneTransition,ready.scope));
    // ファイルを必要としない C++ 定義と、同じ内容を JSON から構築した場合を比較する。
    PhaseDesc linked;
    linked.initial = "Talk";
    auto& phase = linked.phases["Talk"];
    phase.SetState("Guide",NPCState::Present);
    phase.events.push_back({"Guide","Result"});
    linked.phases["Again"] = phase;
    auto validate = [&](const PhaseDesc& data, const ScenarioDesc& result) {
        int reads = 0;
        data.ValidateDependencies(bus.Registry(),{},{"Guide"},[&](const std::string& id) {
            CHECK(id == "Result");
            ++reads;
            return result;
        });
        CHECK(reads == 1);
    };
    ScenarioDesc code{.eventID="Result", .start="a"};
    code.lines["a"] = {.text="Done", .routes={{.emission=EventEmissionDesc{"Trial.Ready"}}}};
    validate(linked,code);
    FlowProject project{.flow=flow};
    project.scenarios.emplace("Result",code);
    CHECK(Rejects([&] { project.Validate(bus.Registry()); }));
    auto& play = project.scenes["Play"];
    play.phases = linked;
    CHECK(Rejects([&] { project.Validate(bus.Registry()); }));
    play.placements.npcs = {"Guide"};
    CHECK(Rejects([&] { project.Validate(bus.Registry()); }));
    play.placements.interactions["Guide"] = {false, 2.f, "Talk", false};
    project.Validate(bus.Registry());
    auto& start = play.phases->phases.at("Talk");
    start.interactions["Guide"] = true;
    CHECK(start.InteractionEnabled("Guide", play.placements.interactions.at("Guide")));
    CHECK(start.events.at(0).scenario == "Result");
    auto scoped = project;
    scoped.flow = overrideFlow;
    scoped.scenes.at("Play").phases->phases.at("Talk").transitions.push_back({"Again",{"Trial.Ready"}});
    scoped.Validate(bus.Registry());
    auto links = scoped.ScenarioTransitions();
    CHECK(links.size() == 3);
    CHECK(std::ranges::count_if(links,[&](const auto& link) { return !link.Warning(bus.Registry()).empty(); }) == 2);
    scoped.scenarios.at("Result").lines.at("a").routes.front().emission->scope = EventScope::Scene;
    for (const auto& link : scoped.ScenarioTransitions()) CHECK(link.Warning(bus.Registry()).empty());
    project.scenarios.clear();
    CHECK(Rejects([&] { project.Validate(bus.Registry()); }));
    project.scenarios.emplace("Result",code);
    auto unused = code;
    unused.eventID = "Unused";
    unused.lines.at("a").routes.front().emission->event = "Trial.Unknown";
    project.scenarios.emplace("Unused",unused);
    CHECK(Rejects([&] { project.Validate(bus.Registry()); }));
    validate(ParsePhases(PhasesJson(linked)),ParseScenario(ScenarioJson(scenario)));
    code.lines.at("a").routes.front().emission->event = "Trial.Unknown";
    CHECK(Rejects([&] { validate(linked,code); }));
    code.lines.at("a").routes.front().emission->event = "Trial.Finished";
    CHECK(Rejects([&] { validate(linked,code); }));
    code.eventID = "Other";
    code.lines.at("a").routes.front().emission->event = "Trial.Ready";
    CHECK(Rejects([&] { validate(linked,code); }));
    auto& when = phases.phases.at("A").transitions[0].when;
    int delivered = 0;
    auto connection = bus.ConnectSlot("Trial.Finished", [&](const Event& event) {
        CHECK(when.Matches(event));
        ++delivered;
    });
    int lines{};
    auto shown = bus.ConnectSlot(Events::Scenario::LineShown, [&](const Event& event)
    {
        CHECK(std::get<std::string>(event.payload.at("eventID")) == scenario.Build().eventID);
        CHECK(std::get<std::string>(event.payload.at("lineId")) == "a");
        ++lines;
    });
    ScenarioPlayer player;
    player.Play(bus, [](auto&, auto decide) { decide(0); }, scenario.Build(), {});
    CHECK(delivered == 0);
    bus.Dispatch();
    CHECK(delivered == 1 && lines == 1);
    when.filter["time"] = 3;
    CHECK(Rejects([&] { ValidateEventReferences(bus.Registry(), phases); }));
    auto invalid = scenario.Build();
    auto& payload = invalid.lines.at("a").routes[0].emission->payload;
    payload.erase("stars");
    CHECK(Rejects([&] { ValidateEventReferences(bus.Registry(), invalid); }));
    payload["stars"] = 1;
    payload["grade"] = "C";
    CHECK(Rejects([&] { ValidateEventReferences(bus.Registry(), invalid); }));

    for (auto bad : {
        R"({"events":[{"name":"Trial.Done"},{"name":"Trial.Done"}]})",
        R"({"events":[{"name":"Game.Won"}]})",
        R"({"events":[{"name":"Trial.Done","scope":"World"}]})",
        R"({"events":[{"name":"Trial.Done","fields":[{"name":"n","type":"Int"}]}]})",
        R"({"events":[{"name":"Trial.Done","fields":[{"name":"n","type":"Integer","choices":["X"]}]}]})",
        R"({"events":[{"name":"Trial.Done","signal":"Old"}]})"})
        CHECK(Rejects([&] { ParseEvents(bad); }));
}

int main()
{
    EventDocuments();
    EventDelivery();
    SceneSubscriptions();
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
    CHECK(registry.Make(Events::Skill::Used, {{"skillId","Scan"},{"targetId","Gate"}}).payload.size() == 2);
    CHECK(registry.Make(Events::Item::Used, {{"itemId","Key"},{"targetId","Gate"}}).payload.size() == 2);
    CHECK(Rejects([&] {
        registry.Make(Events::Skill::Used, {{"skillId","Scan"},{"targetId","Gate"},{"healed",std::int64_t(1)}});
    }));
    CHECK(Rejects([&] {
        registry.Make(Events::Item::Used, {{"itemId","Key"},{"targetId","Gate"},{"healed",std::int64_t(1)}});
    }));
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
