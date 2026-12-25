#include "KitPhase/PhaseController.h"
#include "KitScene/SceneLayoutDocument.h"
#include "TestSupport.h"

using namespace toy::kit;

static const Event death{.name="Character.Died", .payload={{"role","Enemy"}}};

static void CheckField(const std::string& scene, const std::string& scenario)
{
    const auto root = "Game/OniTaiji/KitGear/Scenes/" + scene + "/";
    auto document = ReadPhases(root + "Phases.json");
    auto layout = LoadSceneLayout(root + "Layout.json");
    CHECK(layout);
    std::vector<std::string> enemies, npcs;
    for (const auto& item : layout->desc.spawners) enemies.push_back(item.id);
    for (const auto& item : layout->desc.npcs) npcs.push_back(item.targetId);
    document.ValidateReferences(enemies, npcs, [&](const auto& id) { return id == scenario; });
    CHECK(ParsePhases(PhasesJson(document)) == document);
    const auto& talk = document.phases.at("MasterEvent").events.at(0);
    CHECK(talk.target == "Master" && talk.scenario == scenario && talk.requireGrounded);

    PhaseController phases;
    phases.Start(std::move(document));
    CHECK(!phases.HandleEvent({.name="Character.Died", .payload={{"role","NPC"}}}));
    for (int i = 0; i < 9; ++i) phases.HandleEvent(death);
    CHECK(phases.Current() == "Exploration" && !phases.State()->Present("Master"));
    for (const auto& id : enemies) CHECK(phases.State()->Spawner(id) == SpawnerState::Active);
    for (const auto& id : npcs) CHECK(phases.State()->Present(id) == (id != "Master"));
    phases.HandleEvent(death);
    CHECK(phases.Current() == "MasterEvent");
    phases.HandleEvent(death);
    const auto expected = scene == "Field" ? SpawnerState::ExitStage : SpawnerState::Paused;
    for (const auto& id : enemies) CHECK(phases.State()->Spawner(id) == expected);
    for (const auto& id : npcs) CHECK(phases.State()->Present(id));
    CHECK(!phases.HandleEvent({.name="OniTaiji.GoSnow"}));
}

int main()
{
    CheckField("Field", "MasterTalk");
    CheckField("Snow", "SnowMasterTalk");
    auto ordered = ParsePhases(R"({"initial":"A","phases":{"A":{"transitions":[
        {"event":"Test.Z","next":"A"},{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"},{"event":"Test.A","next":"A"}]}}})");
    ordered.phases.at("A").SetState("Guide", NPCState::ExitStage);
    CHECK(!ordered.phases.at("A").Present("Guide"));
    ordered.Rename("A", "Loop");
    CHECK(ParsePhases(PhasesJson(ordered)) == ordered);
    CHECK(ordered.phases.at("Loop").transitions[1].when.count == 2);
    PhaseDocument invalidCode;
    invalidCode.initial = "A";
    invalidCode.phases["A"].transitions.push_back({"Missing", {"Test.Next"}});
    try
    {
        invalidCode.Validate();
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    PhaseController phases;
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"transitions":[{"event":"Test.Next","next":"B"}]},
        "B":{"spawners":{"Boss":"Once"},"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":1,"next":"A"}]}
    }})"));
    try
    {
        phases.Start(invalidCode);
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    CHECK(phases.Current() == "A");
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Inactive);
    for (auto scope : {EventScope::Self, EventScope::Target, EventScope::Broadcast})
        CHECK(!phases.HandleEvent({.name="Test.Next", .scope=scope}));
    CHECK(phases.HandleEvent({.name="Test.Next", .scope=EventScope::Phase}));
    CHECK(!phases.HandleEvent({.name="Test.Next"}));
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Once);
    phases.HandleEvent(death);
    CHECK(phases.Current() == "A");
    // A に再入場したときに未達の条件の回数もリセットする。
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"transitions":[{"event":"Character.Died","count":2,"next":"B"},
                            {"event":"Test.Reset","next":"A"}]},"B":{}}})"));
    CHECK(!phases.HandleEvent(death));
    CHECK(phases.HandleEvent({.name="Test.Reset"}));
    CHECK(!phases.HandleEvent(death));
    CHECK(phases.HandleEvent(death) && phases.Current() == "B");
    // 入場待ちの台本は退場時に破棄し、再入場では遅延を最初から計る。
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"events":[{"trigger":"PhaseStart","scenario":"Intro","delay":1}],
             "transitions":[{"event":"Test.Next","next":"B"}]},
        "B":{"transitions":[{"event":"Test.Back","next":"A"}]}}})"));
    CHECK(!phases.AdvanceScenario(.5f));
    CHECK(phases.HandleEvent({.name="Test.Next"}));
    CHECK(!phases.AdvanceScenario(2.f));
    CHECK(phases.HandleEvent({.name="Test.Back"}));
    CHECK(!phases.AdvanceScenario(.5f));
    CHECK(phases.AdvanceScenario(.5f) == "Intro");
    CHECK(!phases.AdvanceScenario(1.f));
    for (const auto* invalid : {
        R"({"events":[{"trigger":"PhaseStart","scenario":"Intro","delay":-1}]})",
        R"({"events":[{"trigger":"PhaseStart","scenario":"Intro"},{"trigger":"PhaseStart","scenario":"Intro"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":false},"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Monster"},"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"typo":"Enemy"},"next":"A"}]})",
        R"({"transitions":[{"signal":"Next","next":"A"}]})",
        R"({"transitions":[{"enemyDefeats":10,"next":"A"}]})",
        R"({"transitions":[{"event":"Test.S","next":"A"},{"event":"Test.S","next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"},{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":0,"next":"A"}]})",
        R"({"transitions":[{"event":"Test.Next","next":"Missing"}]})",
        R"({"spawners":{"Boss":"Present"}})",
        R"({"npcs":{"Master":"Active"}})",
        R"({"spawners":{"BadID":"Active"}})",
        R"({"onExit":[{"type":"StartSpawner"}]})",
        R"({"onEnter":[{"type":"SpawnNPC","target":"Master"}]})",
        R"({"onEnter":[{"type":"StopSpawner"}]})"})
    {
        try
        {
            auto d = ParsePhases(std::string(R"({"initial":"A","phases":{"A":)") + invalid + "}}");
            d.ValidateReferences({"Boss"}, {"Master"}, [](const auto& id) { return id == "Intro"; });
            CHECK(false);
        }
        catch (const std::invalid_argument&) {}
    }
}
