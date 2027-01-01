#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "KitCharacter/CharacterRuntime.h"
#include "TestSupport.h"
#include "KitCharacter/Module/CharacterAPIExporter.h"
#include <fstream>
#include <chrono>
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
using toy::kit::CharacterDesc;
using toy::kit::CharacterRole;
using namespace toy::kit::runtime;

// キャラクターの実行環境を組み立て、状態の遷移とアクションの寿命を検証する。
int main()
{
    using namespace toy::kit::character;
    for (const auto* name : {"Momotaro", "Cactoro", "Master"})
    {
        const auto data = ReadCharacter(std::filesystem::path("Game/OniTaiji/KitGear/Characters") /
                                        (std::string(name) + ".json"));
        auto copy = ParseCharacter(CharacterJson(data));
        CHECK(copy == data);
        CHECK(copy.stateGraph == data.id);
        auto legacy = CharacterJson(data);
        legacy.insert(legacy.find('{') + 1, R"("actions":["Obsolete"],)");
        try
        {
            ParseCharacter(legacy);
            CHECK(false);
        }
        catch (const std::invalid_argument& e)
        {
            CHECK(std::string(e.what()).find("actions") != std::string::npos);
        }
        CHECK(CharacterJson(copy).find("\"actions\"") == std::string::npos);
    }
    CharacterRegistry::Link("WithoutModules", [] {});
    CHECK(!CharacterRegistry::TryCatalog("WithoutModules"));
    try
    {
        CharacterRegistry::Catalog("WithoutModules");
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    try
    {
        CharacterRegistry::TryCatalog("Unlinked");
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }

    struct Go final : toy::kit::InstantAction
    {
        std::string Id() const override { return "Probe.Go"; }
        std::string Description() const override { return "go"; }
        bool Execute(toy::kit::Character&, const ActionRequest&) override { return true; }
    };
    struct Wait final : toy::kit::Behavior
    {
        std::string Id() const override { return "Probe.Wait"; }
        std::vector<std::string> RequiredActions() const override { return {"Probe.Go"}; }
        BehaviorArgs Defaults() const override { return {{"seconds", 2.f}}; }
    };
    struct Skills : toy::kit::CharacterModule
    {
        void RegisterActions() override { Action<Go>(); }
    };
    struct Rules : toy::kit::CharacterModule
    {
        void RegisterBehaviors() override
        {
            Behavior<Wait>().Lua("Wait.lua").Slot("move", {"移動", "Probe.Go", "Probe.Go"});
            LuaBehavior("Probe.Route").Script("Route.lua").Require("Probe.Go").Defaults({{"speed", 2}});
        }
        void RegisterStates() override
        {
            StateMachine<toy::kit::IdleStateMachine>("Common").AssignTo("One").AssignTo("Two");
            auto graph = Graph("Probe", "Waiting");
            graph.Agent().detectionDistance = 20.f;
            graph.State("Waiting").Behavior<Wait>().BindAction("move", "Probe.Go").Parameters({{"seconds", 3.f}}).On("Probe.Ready", "Done");
            graph.State("Done").Behavior("ToyKit.Inactive");
        }
        void RegisterConditions() override { Condition("Probe.Ready", [](const Observation&) { return true; }); }
    };
    using toy::kit::CharacterModule;
    CharacterRegistry::Link("Probe", [] {
        CharacterRegistry::AddModule("Probe", &CharacterModule::Install<Skills>);
        CharacterRegistry::AddModule("Probe", &CharacterModule::Install<Rules>);
    });
    auto probe = CharacterRegistry::Catalog("Probe");
    CharacterRegistry::AddModule("Probe", &CharacterModule::Install<Skills>);
    CHECK(CharacterAPIJson(CharacterRegistry::Catalog("Probe"), "Probe") == CharacterAPIJson(probe, "Probe"));
    const auto catalog = nlohmann::json::parse(CharacterAPIJson(probe, "Probe"));
    CHECK(catalog.at("stateGraphs").at("Probe").at("states").at(0).at("actionBindings").at("move") == "Probe.Go");
    CHECK(probe.behaviors.at("Probe.Wait").actionSlots.at("move").preset == "Probe.Go");
    CHECK(probe.actions.contains("Probe.Go") && probe.conditions.contains("Probe.Ready"));
    CHECK(probe.behaviors.at("Probe.Wait").requiredActions.at(0) == "Probe.Go");
    CHECK(probe.behaviors.at("Probe.Wait").defaults.at("seconds") == 2.f);
    CHECK(probe.behaviors.at("Probe.Wait").script == "Wait.lua" && probe.behaviors.at("Probe.Wait").create);
    const auto& route = probe.behaviors.at("Probe.Route");
    CHECK(!route.create && route.script == "Route.lua" && route.requiredActions.at(0) == "Probe.Go");
    CHECK(route.defaults.at("speed") == 2);
    CHECK(probe.actions.at("Probe.Go").handler && !probe.actions.at("Probe.Go").Ongoing());
    try
    {
        CharacterModule::Install<Skills>(probe);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }

    struct InvalidScript : CharacterModule
    {
        void RegisterBehaviors() override { LuaBehavior("Probe.Bad").Script("../Bad.lua"); }
    };
    try
    {
        CharacterModule::Install<InvalidScript>(probe);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    CHECK(!probe.behaviors.contains("Probe.Bad"));

    struct Invalid : CharacterModule
    {
        void RegisterStates() override
        {
            Graph("Invalid", "A").State("A").Behavior<Wait>().On("Probe.Ready", "Missing");
        }
    };
    try
    {
        CharacterModule::Install<Invalid>(probe);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    CHECK(!probe.nativeGraphs.contains("Invalid"));
    struct Duplicate : CharacterModule
    {
        void RegisterStates() override { Graph("Probe", "A").State("A").Behavior<Wait>(); }
    };
    try
    {
        CharacterModule::Install<Duplicate>(probe);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }

    // Studio なしで登録したモジュールから出力し、照合時は壊れたファイルを変更しない。
    {
        namespace fs = std::filesystem;
        using toy::kit::CharacterAPIExporter;
        const auto dir = fs::temp_directory_path() /
            ("ToyApi-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const toy::kit::DefinitionPaths paths(dir, {dir, {{"Characters", "Actors"}}});
        CHECK(!CharacterAPIExporter::Export("WithoutModules", paths));
        CHECK(!fs::exists(dir));
        CHECK(CharacterAPIExporter::Export("Probe", paths));
        CHECK(CharacterAPIExporter::Verify("Probe", paths));
        CharacterDefinitions cache;
        const auto path = dir / "Probe.json";
        CharacterDesc one;
        one.id = "One";
        one.stateGraph = "Other";
        CHECK(probe.GraphId(one) == "Common" && probe.assignments.at("Two") == "Common");
        const auto& original = probe.nativeGraphs.at("Probe");
        auto graph = cache.Graph(path, &original);
        CHECK(graph.agent.detectionDistance == 20.f && graph.states.front().parameters.at("seconds") == 3.f);
        CHECK(graph.states.front().behavior == "Probe.Wait" && graph.transitions.front().to == "Done");
        graph.initial = "Done";
        try
        {
            BehaviorOverrides(original, graph);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
        graph = original;
        graph.states.front().parameters.clear();
        graph.states.front().signalBindings = {{"arrived", "Probe.Arrived"}};
        graph.states.front().actionBindings = {{"attack", "Probe.Go"}, {"optional", ""}};
        CHECK(ParseDefinition(DefinitionJson(graph), graph.id).states == graph.states);
        CharacterRegistry::BehaviorSpec spec;
        spec.actionSlots["attack"] = {"攻撃", "Melee", "ToyKit.Melee"};
        spec.actionSlots["optional"] = {"任意", "Melee", "ToyKit.Melee", false};
        CHECK(spec.ResolveActions().ids == std::vector<std::string>{"ToyKit.Melee"});
        const auto resolved = spec.ResolveActions(graph.states.front().actionBindings);
        CHECK(resolved.ids == std::vector<std::string>{"Probe.Go"});
        CHECK(!resolved.slots.contains("optional"));
        for (const auto* key : {"unknown", "attack"})
        {
            try
            {
                spec.ResolveActions({{key, ""}});
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
        }
        graph.states.front().implementation = "Lua";
        std::ofstream(path) << BehaviorOverrides(original, graph);
        cache.Clear();
        CHECK(DefinitionJson(cache.Graph(path, &original)) == DefinitionJson(graph));
        const auto valid = nlohmann::json::parse(DefinitionJson(original));
        for (const char* pointer : {"", "/agent", "/states/0", "/transitions/0"})
        {
            auto json = valid;
            json[nlohmann::json::json_pointer(pointer)]["typo"] = 1;
            try
            {
                ParseDefinition(json.dump(), original.id);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
        }
        auto updated = original;
        updated.states.front().parameters["newKey"] = 10;
        CHECK(ApplyOverrides(updated, path).states.front().parameters.at("newKey") == 10);
        CHECK(cache.Graph(dir / "Second.json", &original).states.front().implementation == "C++");
        std::ofstream(path) << R"({"version":1,"graph":"Probe","states":{"Waiting":{"initial":"Done"}}})";
        try
        {
            ApplyOverrides(original, path);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
        const auto lua = dir / "Generated/BehaviorAPI.lua";
        fs::create_directories(dir / "Actors");
        std::ofstream(dir / "Actors/Bad.json") << "{";
        bool invalid = false;
        try { CharacterAPIExporter::Verify("Probe", paths); }
        catch (const std::exception&) { invalid = true; }
        CHECK(invalid);
        fs::remove(dir / "Actors/Bad.json");
        std::ofstream(lua) << "stale";
        bool stale = false;
        try
        {
            CharacterAPIExporter::Verify("Probe", paths);
        }
        catch (const std::runtime_error&)
        {
            stale = true;
        }
        CHECK(stale && fs::file_size(lua) == 5);
        CHECK(CharacterAPIExporter::Export("Probe", paths));
        CHECK(CharacterAPIExporter::Verify("Probe", paths));
        fs::remove_all(dir);
    }

    // 登録途中で失敗した場合に不完全な一覧を公開せず、次回は最初からやり直す。
    static int attempts = 0;
    CharacterRegistry::Link("Retry", [] {
        CharacterRegistry::AddModule("Retry", &CharacterModule::Install<Skills>);
        if (!attempts++)
        {
            throw std::runtime_error("interrupted");
        }
        CharacterRegistry::AddModule("Retry", &CharacterModule::Install<Rules>);
    });
    bool interrupted = false;
    try
    {
        CharacterRegistry::Catalog("Retry");
    }
    catch (const std::runtime_error&)
    {
        interrupted = true;
    }
    CHECK(interrupted && CharacterRegistry::Catalog("Retry").conditions.contains("Probe.Ready"));
    CHECK(attempts == 2);

    AbilityResource magic{toy::kit::ResourcePool(25), {}};
    CHECK(!magic.TryUse(10, 2, [] { return false; }));
    CHECK(magic.pool.Value() == 25 && magic.cooldown.IsReady());
    CHECK(!magic.TryUse(26, 2, [] { CHECK(false); return true; }));
    CHECK(magic.TryUse(10, 2, [] { return true; }));
    CHECK(!magic.TryUse(10, 4, [] { CHECK(false); return true; }));
    CHECK(magic.pool.Value() == 15);
    magic.cooldown.Update(2);
    CHECK(magic.TryUse(15, 4, [] { return true; }));
    CHECK(magic.pool.Value() == 0);
    CharacterRegistry registration;
    registration.RegisterBehavior<Behavior>("Test.Wait", {});
    try
    {
        registration.RegisterBehavior<Behavior>("Test.Wait", {});
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    ActionSpec test{"Test.Action", "test", [](auto&, const auto&){ return true; }};
    registration.RegisterAction(test);
    try
    {
        registration.RegisterAction(test);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    CharacterRegistry::ActionSlot motion{"待機", "PlayMotion", "", false};
    motion.motionForm = CharacterRegistry::ActionSlot::MotionForm::Single;
    ActionSpec playback;
    playback.preset = "PlayMotion";
    CHECK(!motion.Accepts(playback));
    playback.singlePlayback = true;
    CHECK(motion.Accepts(playback));
    motion.motionForm = CharacterRegistry::ActionSlot::MotionForm::Dynamic;
    CHECK(!motion.Accepts(playback));
    playback.argument = ActionArgument::Motion;
    CHECK(motion.Accepts(playback));
    CharacterDesc npc;
    npc.stateGraph = "Probe";
    npc.role = CharacterRole::NPC;
    StateGraph graph{"Probe", "Wait", {{"Wait","Test.Wait",{},{}}, {"Later","Test.Wait",{},{}}}, {}};
    registration.behaviors.at("Test.Wait").requiredActions = {"Test.Action", "Test.Action"};
    ValidateCharacterGraph(registration, npc, graph);
    auto withSlots = registration;
    auto& mapped = withSlots.behaviors.at("Test.Wait");
    mapped.requiredActions.clear();
    mapped.actionSlots["attack"] = {"攻撃", "Melee", "Test.Action"};
    try
    {
        ValidateCharacterGraph(withSlots, npc, graph);
        CHECK(false);
    }
    catch (const std::invalid_argument& e)
    {
        CHECK(std::string(e.what()).find("incompatible Action") != std::string::npos);
    }
    withSlots.actions.at("Test.Action").preset = "Melee";
    ValidateCharacterGraph(withSlots, npc, graph);
    auto invalidNpc = npc;
    invalidNpc.combat.emplace();
    try
    {
        ValidateCharacterGraph(registration, invalidNpc, graph);
        CHECK(false);
    }
    catch (const std::invalid_argument& e)
    {
        CHECK(std::string(e.what()) == "NPC does not allow combat");
    }
    const auto users = registration.CollectActionUsers(graph);
    CHECK(users.size() == 1 && users.at("Test.Action") == std::vector<std::string>({"Wait","Later"}));
    registration.actions.at("Test.Action").playerOnly = true;
    try
    {
        ValidateCharacterGraph(registration, npc, graph);
        CHECK(false);
    }
    catch (const std::invalid_argument& e)
    {
        CHECK(std::string(e.what()).find("player-only") != std::string::npos);
    }
    npc.role = CharacterRole::Player;
    ValidateCharacterGraph(registration, npc, graph);
    CharacterStateMachine machine;
    std::vector<std::pair<std::string, Phase>> events;
    int changes{};
    machine.Start("Patrol", {"Patrol","Battle","Event","Talk","Dead"},
                  [&](auto id, auto phase, const Transition* change)
    {
        events.emplace_back(id, phase);
        if (change)
        {
            CHECK(phase == Phase::Exit && id == "Patrol" && change->to == "Battle");
            CHECK(change->reason == "Seen");
            ++changes;
        }
    });
    machine.Advance(2);
    CHECK(!machine.Apply({Operation::Pop, {}}));
    CHECK(!machine.Apply({Operation::Change, "Missing"}));
    CHECK(machine.Apply({Operation::Push, "Event"}));
    machine.Advance(1);
    CHECK(machine.Apply({Operation::Push, "Talk"}));
    CHECK(!machine.Apply({Operation::Push, "Patrol"}));
    CHECK(machine.Apply({Operation::Pop, {}}));
    CHECK(machine.Current() == "Event" && machine.Elapsed() == 1);
    CHECK(machine.Apply({Operation::Pop, {}}));
    CHECK(machine.Current() == "Patrol" && machine.Elapsed() == 2);
    CHECK(events.size() == 9 && events[1].second == Phase::Suspend && events.back().second == Phase::Resume);
    CHECK(machine.Apply({Operation::Change, "Battle", "Seen"}));
    CHECK(machine.Elapsed() == 0);
    CHECK(machine.Apply({Operation::Push, "Event"}));
    CHECK(machine.Apply({Operation::Reset, "Dead"}));
    CHECK(machine.Depth() == 1 && machine.Current() == "Dead");
    CHECK(!machine.Apply({Operation::Pop, {}}));
    CHECK(events[13] == std::make_pair(std::string("Event"), Phase::Exit));
    CHECK(events[14] == std::make_pair(std::string("Battle"), Phase::Exit));
    machine.Stop();
    CHECK(changes == 1);
    machine.Stop();
    CHECK(events.size() == 17);
}
