#include "KitPhase/PhaseController.h"
#include "TestSupport.h"
#include <fstream>

using namespace toy::kit;

static void CheckField(const std::string& scene, const std::string& scenario)
{
    auto document = ReadPhases("Game/OniTaiji/KitGear/Scenes/" + scene + "/Phases.json");
    CHECK(document.deferredNPCs.contains("Master"));
    const auto& talk = document.phases.at("MasterEvent").events.at(0);
    CHECK(talk.target == "Master" && talk.scenario == scenario && talk.requireGrounded);

    PhaseController phases;
    std::vector<PhaseAction> actions;
    phases.Start(std::move(document), [&](const auto& action) { actions.push_back(action); });
    for (int i = 0; i < 9; ++i)
    {
        phases.EnemyDefeated();
    }
    CHECK(phases.Current() == "Exploration" && actions.empty());
    phases.EnemyDefeated();
    CHECK(phases.Current() == "MasterEvent");
    phases.EnemyDefeated();
    CHECK(actions.size() == 2);
    CHECK(actions[0].kind == PhaseAction::Kind::StopSpawner);
    CHECK(actions[1].kind == PhaseAction::Kind::SpawnNPC && actions[1].target == "Master");
    CHECK(!phases.EmitSignal("GoSnow"));
}

int main(int argc, char** argv)
{
    CheckField("Field", "MasterTalk");
    CheckField("Snow", "SnowMasterTalk");
    CHECK(argc == 2);
    const auto file = std::filesystem::path(argv[1]) / "PhaseControllerTests.json";
    std::ofstream(file) << R"({"initial":"A","phases":{
        "A":{"transitions":[{"signal":"Next","next":"B"}],"onExit":[{"type":"StopSpawner"}]},
        "B":{"onEnter":[{"type":"StartSpawner"}],"transitions":[{"enemyDefeats":1,"next":"A"}]}
    }})";
    PhaseController phases;
    std::vector<PhaseAction::Kind> actions;
    phases.Start(ReadPhases(file), [&](const auto& action) { actions.push_back(action.kind); });
    CHECK(phases.EmitSignal("Next"));
    CHECK(!phases.EmitSignal("Next"));
    CHECK(actions.size() == 2 && actions[0] == PhaseAction::Kind::StopSpawner
          && actions[1] == PhaseAction::Kind::StartSpawner);
    phases.EnemyDefeated();
    CHECK(phases.Current() == "A");

    for (const auto* invalid : {
        R"({"transitions":[{"enemyDefeats":0,"next":"A"}]})",
        R"({"transitions":[{"signal":"Next","next":"Missing"}]})",
        R"({"onEnter":[{"type":"Unknown"}]})"})
    {
        std::ofstream(file) << R"({"initial":"A","phases":{"A":)" << invalid << "}}";
        try
        {
            ReadPhases(file);
            CHECK(false);
        }
        catch (const std::invalid_argument&) {}
    }
    std::filesystem::remove(file);
}
