#include "KitPhase/PhaseController.h"
#include "KitScene/SceneLayoutDocument.h"
#include "TestSupport.h"

using namespace toy::kit;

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
    for (int i = 0; i < 9; ++i) phases.EnemyDefeated();
    CHECK(phases.Current() == "Exploration" && !phases.State()->Present("Master"));
    for (const auto& id : enemies) CHECK(phases.State()->Spawner(id) == SpawnerState::Active);
    for (const auto& id : npcs) CHECK(phases.State()->Present(id) == (id != "Master"));
    phases.EnemyDefeated();
    CHECK(phases.Current() == "MasterEvent");
    phases.EnemyDefeated();
    for (const auto& id : enemies) CHECK(phases.State()->Spawner(id) == SpawnerState::Paused);
    for (const auto& id : npcs) CHECK(phases.State()->Present(id));
    CHECK(!phases.EmitSignal("GoSnow"));
}

int main()
{
    CheckField("Field", "MasterTalk");
    CheckField("Snow", "SnowMasterTalk");
    auto ordered = ParsePhases(R"({"initial":"A","phases":{"A":{"transitions":[
        {"signal":"Z","next":"A"},{"enemyDefeats":2,"next":"A"},{"signal":"A","next":"A"}]}}})");
    ordered.Rename("A", "Loop");
    CHECK(ParsePhases(PhasesJson(ordered)) == ordered);
    CHECK(ordered.phases.at("Loop").transitions[1].enemyDefeats == 2);
    PhaseDocument invalidCode;
    invalidCode.initial = "A";
    invalidCode.phases["A"].transitions.push_back({"Missing", "Next", {}});
    try
    {
        invalidCode.Validate();
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    PhaseController phases;
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"transitions":[{"signal":"Next","next":"B"}]},
        "B":{"spawners":{"Boss":"Once"},"transitions":[{"enemyDefeats":1,"next":"A"}]}
    }})"));
    try
    {
        phases.Start(invalidCode);
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    CHECK(phases.Current() == "A");
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Inactive);
    CHECK(phases.EmitSignal("Next"));
    CHECK(!phases.EmitSignal("Next"));
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Once);
    phases.EnemyDefeated();
    CHECK(phases.Current() == "A");
    for (const auto* invalid : {
        R"({"transitions":[{"signal":"S","next":"A"},{"signal":"S","next":"A"}]})",
        R"({"transitions":[{"enemyDefeats":1,"next":"A"},{"enemyDefeats":2,"next":"A"}]})",
        R"({"transitions":[{"enemyDefeats":0,"next":"A"}]})",
        R"({"transitions":[{"signal":"Next","next":"Missing"}]})",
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
            d.ValidateReferences({"Boss"}, {"Master"}, [](const auto&) { return false; });
            CHECK(false);
        }
        catch (const std::invalid_argument&) {}
    }
}
