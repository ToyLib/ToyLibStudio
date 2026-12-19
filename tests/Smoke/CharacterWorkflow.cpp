#include "TestSupport.h"
#include "ToyKit.h"
#include "ToyLib.h"
#include "KitScript/LuaBehavior.h"
#include "Utils/JsonHelper.h"
#include "../../tools/Studio/CharacterDesigner/Project.h"
#include "../../tools/Studio/CharacterDesigner/StatePanel.h"
#include "../../tools/Studio/CharacterDesigner/PlayerTest.h"
#include "../../tools/Studio/CharacterDesigner/BehaviorTest.h"
#include "../../Game/OniTaiji/Scenes/FieldScene.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {
using namespace toy::kit;
using namespace toy::kit::character;
using namespace character_designer;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
const Project oni{"Game/OniTaiji"}, relay{"Game/StarRelay"};

CharacterData Open(const Project& project, const std::string& id)
{
    const auto entries = ListCharacters(project.Characters());
    const auto file = project.Characters() / (id + ".json");
    CHECK(std::ranges::any_of(entries, [&](const auto& e) { return e.file == file; }));
    auto data = ReadCharacter(file);
    CHECK(data.id == id);
    return data;
}

void SaveCopies()
{
    const auto assets = oni.game / "Assets";
    auto hero = Open(oni, "Toby");
    hero.id = "TrialHero";
    hero.name = "Trial hero";
    CHECK(hero.behavior.machine);
    CHECK(states::Replace(*hero.behavior.machine, 1, "Combat", false));
    hero.player.breakDistance = 17;
    SaveCharacter(oni.Characters(), hero, false, assets);

    auto npc = Open(oni, "Noriko");
    npc.id = "TrialGuide";
    npc.name = "Trial guide";
    CHECK(states::Convert(npc.behavior));
    auto& m = *npc.behavior.machine;
    CHECK(states::Replace(m, 0, "Roam", false));
    m.states[0].behavior = "ToyKit.Wander";
    m.states[0].parameters = {{"radius", 3}};
    SaveScript(assets, "Scripts/TrialWatch.lua", ReadScript(assets, "Scripts/Watch.lua"), nullptr);
    states::Add(m, {"Watch", "ToyKit.Lua", "Scripts/TrialWatch.lua", {{"noticeDistance", 4}}});
    m.transitions = {{"Roam", "Watch", "ToyKit.TargetWithin", {{"distance", 6}}},
                     {"Watch", "Roam", "ToyKit.TargetBeyond", {{"distance", 8}}},
                     {"Watch", "Roam", "ToyKit.NoTarget", {}}};
    SaveCharacter(oni.Characters(), npc, false, assets);
    for (const auto* data : {&hero, &npc})
    {
        CHECK(CharacterJson(Open(oni, data->id)) == CharacterJson(*data));
        std::ofstream expected(data->id + ".expected");
        expected << CharacterJson(*data);
        CHECK(expected.good());
    }
}

struct TrialField : onitaiji::FieldScene
{
    Prefab* guide = nullptr;
    using FieldScene::PlayerStates;
    using FieldScene::mPlayer;
    void DefineWorld() override
    {
        FieldScene::DefineWorld();
        OnNPCSpawned("TrialGuide", [this](Prefab& body) {
            CHECK(!guide);
            guide = &body;
        });
    }
};

struct Workflow : toy::Application
{
    bool writing;
    explicit Workflow(bool write) : writing(write) { oni.Mount(*GetAssetManager()); }

    void Switch(const Project& project)
    {
        GetRenderer()->WaitIdle();
        GetActorManager()->Finalize();
        GetAssetManager()->UnloadData(toy::Mount::Assets);
        GetAssetManager()->UnloadData(StudioPaths::Root);
        project.Mount(*GetAssetManager());
    }

    void InitGame() override
    {
        if (writing) SaveCopies();
        const auto hero = Open(oni, "TrialHero"), npc = Open(oni, "TrialGuide");
        for (const auto* data : {&hero, &npc})
        {
            std::ifstream file(data->id + ".expected");
            CHECK(file && CharacterJson(*data) == std::string(std::istreambuf_iterator<char>(file), {}));
        }
        const auto start = Clock::now();
        {
            PlayerTest player(*this, hero, PlayerTestMode::Free, hero);
            BehaviorTest guide(*this, npc, Vector3(0, 0, 5), hero);
            CHECK(player.States().ForceState("Combat"));
            player.Update(.016f);
            CHECK(player.States().Current() == "Combat");
            guide.Update(.016f);
            guide.Update(.016f);
            CHECK(guide.States()->Current() == "Watch");
            auto* lua = dynamic_cast<LuaBehavior*>(guide.States()->Behavior());
            CHECK(lua && lua->IsReady());
            // At distance 5, only the saved override (4) differs from Watch.lua's default (8).
            const auto fields = lua->InspectSelf();
            CHECK(std::ranges::find(fields, std::pair<std::string, std::string>{"state", "Waiting"}) != fields.end());
            guide.MoveTarget(Vector3(0, 0, 9));
            guide.Update(.016f);
            guide.Update(.016f);
            CHECK(guide.States()->Current() == "Roam");
        }
        Switch(relay);
        {
            const auto other = Open(relay, "Toby");
            CHECK(!other.behavior.machine);
            PlayerTest player(*this, other, PlayerTestMode::Free, other);
            CHECK(!player.States().HasStates());
            CHECK(!CharacterStateRegistry::ForAssets(GetAssetManager()->ResolvePath(toy::Mount::Assets, {}),
                CharacterRole::Player).behaviors.Entries().contains("OniTaiji.Field"));
        }
        Switch(oni);
        CHECK(CharacterJson(Open(oni, hero.id)) == CharacterJson(hero));
        std::cout << "preview and project switch ms " << std::chrono::duration<double, std::milli>(Clock::now()-start).count() << '\n';
        if (writing) return;
        TrialField field;
        const auto init = Clock::now();
        field.Init({this});
        CHECK(field.guide && field.mPlayer && field.PlayerStates() && field.PlayerStates()->FindBehavior("Combat"));
        CHECK(!field.PlayerStates()->FindBehavior("Battle"));
        const auto ready = Clock::now();
        for (int i = 0; i < 120; ++i) field.Tick(1.f / 60);
        std::cout << "Field init ms " << std::chrono::duration<double, std::milli>(ready-init).count()
                  << " mean Tick us " << std::chrono::duration<double, std::micro>(Clock::now()-ready).count()/120 << '\n';
        CHECK(field.PlayerStates()->ForceState("Combat"));
        field.Tick(.016f);
        CHECK(field.PlayerStates()->Current() == "Combat");
        field.Unload();
    }
};
} // namespace

int CharacterWorkflow(bool writing)
{
    CHECK(fs::exists(".workflow-scratch"));
    Workflow app(writing);
    if (!app.Initialize()) return 1;
    app.Shutdown();
    std::cout << "Character workflow passed\n";
    return 0;
}
