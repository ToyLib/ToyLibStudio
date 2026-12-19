#include "TestSupport.h"
#include "CharacterDesigner/Project.h"
#include <chrono>
#include <fstream>
using namespace character_designer;
namespace fs = std::filesystem;

int main()
{
    auto dir = fs::temp_directory_path() / ("ToyBehavior-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{dir};
    fs::copy("Game/StarRelay", dir / "StarRelay", fs::copy_options::recursive);
    const Project project{dir / "StarRelay"};
    BehaviorIndex index;
    index.Refresh(project);
    CHECK(index.issues.empty() && index.users.at("Receptionist").size() == 1);
    auto master = index.characters.at("Master");
    auto d = index.definitions.at("Receptionist");
    CreateLuaBehavior(project, "Probe", {"ToyKit.Idle"});
    const auto linked = rt::CharacterRegistry::ForProject(project.game, master);
    CHECK(linked.catalogStatus.empty());
    auto script = linked.behaviors.at("StarRelay.Probe");
    CHECK(script.requiredActions.size() == 1 && !script.create);
    auto lua = rt::MakeLuaStateBehavior(project.game / "Assets" / script.script, "test");
    CHECK(lua->PrepareEnter().empty());
    auto offline = dir / "Offline";
    fs::create_directories(offline / "Studio/Generated");
    const auto api = offline / "Studio/Generated/CharacterAPI.json";
    std::ofstream(api) << rt::CharacterRegistry::Catalog("StarRelay").Metadata("Offline");
    auto catalog = rt::CharacterRegistry::ForProject(offline, master);
    CHECK(catalog.offline && !catalog.actions.at("StarRelay.Magnet").handler);
    CHECK(catalog.behaviors.contains("StarRelay.Welcome"));
    std::ofstream(api) << rt::CharacterRegistry::Catalog("StarRelay").Metadata("Other");
    auto foreign = rt::CharacterRegistry::ForProject(offline, master);
    CHECK(!foreign.actions.contains("StarRelay.Magnet") && !foreign.catalogStatus.empty());
    auto original = rt::DefinitionJson(d);
    master.id = "SecondMaster";
    SaveCharacter(project.Characters(), master, false, project.game / "Assets");
    index.Refresh(project);
    CHECK(index.users.at(d.id).size() == 2);
    d.id = "Copy";
    index.Save(project, d, false);
    CHECK(rt::DefinitionJson(index.definitions.at("Receptionist")) == original);
    CHECK(index.definitions.contains("Copy"));
    d.states[1].parameters["watchScale"] = 2;
    d.transitions[0].operation = rt::Operation::Push;
    d.transitions[1].operation = rt::Operation::Pop;
    d.transitions[1].to.clear();
    index.Save(project, d, true);
    CHECK(rt::DefinitionJson(index.definitions.at("Copy")) == rt::DefinitionJson(d));
    CHECK(rt::DefinitionJson(index.definitions.at("Receptionist")) == original);
    bool rejected = false;
    try { index.Save(project, d, false); }
    catch (const std::exception&) { rejected = true; }
    CHECK(rejected);
    master.stateGraph = d.id;
    master.actions.clear();
    try { index.Validate(project, master, d); CHECK(false); }
    catch (const std::runtime_error& e) { CHECK(std::string(e.what()).find("Waiting: missing action") != std::string::npos); }
    fs::remove(project.game / "Studio/StateGraphs/Receptionist.json");
    index.Refresh(project);
    CHECK(index.issues.size() == 2);
    index.Refresh(Project{dir / "Other"});
    CHECK(index.users.empty() && index.characters.empty() && index.definitions.empty());
}
