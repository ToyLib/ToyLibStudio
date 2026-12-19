#include "KitBehavior/FleeBehavior.h"
#include "TestSupport.h"
#include "KitScript/LuaBehavior.h"
#include <SDL3/SDL.h>
#include "CharacterDesigner/Project.h"
#include "CharacterDesigner/StatePanel.h"
#include "CharacterDesigner/LuaEditor.h"
#include <chrono>
#include "CharacterDesigner/MarkerPanel.h"
#include "TestBody.h"
#include "KitCharacter/CharacterFile.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/NPCRegistry.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/CharacterCombat.h"
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void MarkerEditing()
{
    character_designer::MarkerPanel panel;
    character_designer::MarkerPanel::Markers markers;
    panel.Add(markers, {0, 2.3f, 0});
    panel.Add(markers, markers.front().position);
    CHECK(panel.selected == 1 && markers.size() == 2 && panel.Valid(markers));
    CHECK(markers[1].position == markers[0].position);
    markers[1].id = markers[0].id;
    CHECK(!panel.Valid(markers));
    markers[1].id = "  ";
    CHECK(!panel.Valid(markers));
    markers[1].id = "Head";
    markers[1].position[1] = 2.5f;
    CHECK(panel.Valid(markers) && markers[0].position[1] == 2.3f);
    panel.Remove(markers);
    CHECK(panel.selected == 0 && markers.size() == 1);
    panel.Remove(markers);
    CHECK(markers.empty() && panel.selected == 0);
}

void CharacterFileFormat()
{
    using namespace toy::kit::character;
    CharacterData c;
    CHECK(c.appearance.fitToGroundPlane);
    c.appearance.fitToGroundPlane = false;
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    c.hasCombat = false;
    c.appearance.toon = true;
    c.appearance.contour = 1.001f;
    CHECK(!nlohmann::json::parse(CharacterJson(c)).contains("markers"));
    c.markers.push_back({"Head", {0, 2.5f, 1}});
    const auto saved = nlohmann::json::parse(CharacterJson(c));
    const auto body = MakeCharacterDesc(ParseCharacter(saved.dump()));
    CHECK(!body.fitToGroundPlane);
    CHECK(character_designer::CharacterCpp(c).find("c.appearance.fitToGroundPlane = false") != std::string::npos);
    CHECK(body.toonRender && body.contourFactor == 1.001f);
    CHECK(body.markers.size() == 1 && body.markers.front().id == "Head");
    CHECK(body.markers.front().position[1] == 2.5f);
    CHECK(character_designer::CharacterCpp(c).find("c.markers.push_back") != std::string::npos);
    toy::Application app;
    Body actor(app);
    actor.SetScale(2.f);
    actor.SetPosition(Vector3(5, 1, 0));
    actor.SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    CHECK((actor.LocalToWorldPoint(Vector3(0, 2.5f, 1)) - Vector3(5, 6, -2)).Length() < .001f);
    CHECK(saved.at("version") == 9);
    CHECK(CharacterJson(ParseCharacter(saved.dump())) == CharacterJson(c));

    auto rejected = [](const nlohmann::json& data) {
        try { ParseCharacter(data.dump()); }
        catch (const std::exception&) { return true; }
        return false;
    };
    auto bad = saved;
    bad["appearance"].erase("fitToGroundPlane");
    CHECK(rejected(bad));
    bad = saved;
    bad["markers"].push_back(saved.at("markers").at(0));
    CHECK(rejected(bad));
    bad = saved;
    bad["markers"][0]["id"] = " ";
    CHECK(rejected(bad));
    bad = saved;
    bad["markers"][0]["position"] = {0, 1};
    CHECK(rejected(bad));
    for (int version : {1, 2, 3, 4, 5, 6, 7, 8, 10})
    {
        auto data = saved;
        data["version"] = version;
        CHECK(rejected(data));
    }
    for (const auto* key : {"version", "enableGroundPose", "chase", "footstepVolume", "footstepSound"})
    {
        auto data = saved;
        data.erase(key);
        CHECK(rejected(data));
    }
    auto data = saved;
    data["motions"].erase("wander");
    CHECK(rejected(data));

    c.hasCombat = true;
    for (const auto* key : {"knockback", "approachOnAttack", "maxApproach", "despawnOnDeath"})
    {
        auto combat = nlohmann::json::parse(CharacterJson(c));
        combat["combat"].erase(key);
        CHECK(rejected(combat));
    }
}

void PlayerCameraSettings()
{
    using namespace toy::kit::character;
    CharacterData player;
    player.id = "Hero";
    player.model = "Hero.gltf";
    player.role = CharacterRole::Player;
    auto json = nlohmann::json::parse(CharacterJson(player));
    json["player"].erase("orbitWallCollision");
    json["player"].erase("followWallCollision");
    const auto defaults = MakePlayerDesc(ParseCharacter(json.dump()));
    CHECK(defaults.orbitWallCollision && !defaults.followWallCollision);
    for (bool orbit : {false, true})
        for (bool follow : {false, true})
        {
            player.player.orbitWallCollision = orbit;
            player.player.followWallCollision = follow;
            const auto loaded = ParseCharacter(CharacterJson(player));
            const auto desc = MakePlayerDesc(loaded);
            CHECK(desc.orbitWallCollision == orbit && desc.followWallCollision == follow);
            const auto code = character_designer::CharacterCpp(loaded);
            CHECK((code.find("player.orbitWallCollision") != std::string::npos) == !orbit);
            CHECK((code.find("player.followWallCollision") != std::string::npos) == follow);
        }
}

void BehaviorDataRoundTrip()
{
    using namespace toy::kit::character;
    CharacterData c;
    c.id = "Scout";
    c.model = "Scout.gltf";
    c.role = CharacterRole::Enemy;
    c.behavior.standard = {Routine::Flee, CombatTrigger::OnDamage};
    c.behavior.wanderRadius = 7;
    c.behavior.disengageDistance = 42;
    const auto json = nlohmann::json::parse(CharacterJson(c));
    CHECK(json.at("wanderRadius") == 7 && json.at("combat").at("disengage") == 42);
    const auto loaded = ParseCharacter(json.dump());
    const auto ai = MakeCombatBehaviorDesc(loaded, loaded.behavior.standard);
    CHECK(ai.roaming && ai.wanderRadius == 7 && ai.disengageDistance == 42);
    CHECK(ai.trigger == CombatTrigger::OnDamage);
    const auto idle = MakeCombatBehaviorDesc(loaded, {Routine::Idle, CombatTrigger::OnSight});
    CHECK(!idle.roaming && idle.wanderRadius == 0 && idle.trigger == CombatTrigger::OnSight);
    CHECK(loaded.behavior.standard.routine == Routine::Flee);
    const auto code = character_designer::CharacterCpp(loaded);
    CHECK(code.find("c.behavior.wanderRadius = ") != std::string::npos);
    CHECK(code.find("c.behavior.disengageDistance = ") != std::string::npos);

    c.hasCombat = false;
    CHECK(MakeCombatBehaviorDesc(c, c.behavior.standard).trigger == CombatTrigger::None);
}

void LuaEditing()
{
    using namespace character_designer;
    LuaSource source;
    for (auto kind : {ScriptTemplate::Follow, ScriptTemplate::LookAt, ScriptTemplate::Empty})
    {
        source.Check(NPCScriptTemplate(kind));
        CHECK(source.error.empty());
    }
    source.Check("local x = 1\nlocal = 2");
    CHECK(source.errorLine == 2);
    std::string text = "local x = 1 --[=[\n日本語]=]\nerror('never run')\n";
    source.Check(text);
    CHECK(source.error.empty());
    source.Highlight(text);
    CHECK(source.lines.size() == 4);
    CHECK(source.lines[1].spans.at(0).kind == LuaSource::Kind::Comment);

    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {900, 700};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    LuaEditor editor;
    editor.Open(text);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({800, 500});
    ImGui::Begin("Lua test");
    editor.Draw(text, 250);
    toy::kit::character::CharacterData npc;
    npc.role = toy::kit::character::CharacterRole::NPC;
    npc.behavior.machine = toy::kit::character::StateMachineData{
        "Wait", {{"Wait", "ToyKit.Lua", "Scripts/Watch.lua", {}}, {"Move", "ToyKit.Wander", {}, {}}},
        {{"Wait", "Move", "ToyKit.Elapsed", {{"seconds", 2}}}}};
    character_designer::states::Panel panel;
    bool editingLua = false;
    panel.Draw(npc, "Test/Assets", [&](auto& state) { editingLua = state.id == "Wait"; });
    CHECK(editingLua);
    ImGui::PushID("player");
    toy::kit::character::CharacterData player;
    player.role = toy::kit::character::CharacterRole::Player;
    CHECK(character_designer::states::Convert(player.behavior, true));
    character_designer::states::Add(*player.behavior.machine, {"Battle", "ToyKit.Lua", "Scripts/Input.lua", {}});
    panel.selected = 1;
    editingLua = false;
    panel.Draw(player, "Test/Assets", [&](auto& state) { editingLua = state.id == "Battle"; });
    CHECK(editingLua);
    ImGui::PopID();
    ImGui::End();
    ImGui::Render();
    bool keyword = false, number = false;
    for (auto* list : ImGui::GetDrawData()->CmdLists)
        for (const auto& vertex : list->VtxBuffer)
        {
            keyword |= vertex.col == IM_COL32(209, 157, 255, 255);
            number |= vertex.col == IM_COL32(145, 158, 180, 255);
        }
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
    CHECK(keyword && number);
}

void ProjectCharacterRoundTrip()
{
    using namespace toy::kit::character;
    namespace fs = std::filesystem;
    const auto games = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game";
    for (const char* game : {"OniTaiji", "StarRelay"})
    {
        for (const auto& file : fs::directory_iterator(games / game / "Studio/Characters"))
        {
            if (file.path().extension() != ".json") continue;
            const auto c = ReadCharacter(file.path());
            const auto saved = CharacterJson(c);
            CHECK(CharacterJson(ParseCharacter(saved)) == saved);
            const auto original = nlohmann::json::parse(std::ifstream(file.path()));
            const auto result = nlohmann::json::parse(saved);
            CHECK(result.at("version") == original.at("version"));
            if (original.at("version") == 12)
            {
                CHECK(result.at("stateGraph") == original.at("stateGraph"));
                CHECK(!original.contains("actions") && !result.contains("actions"));
                CHECK(character_designer::CharacterCpp(c).find(c.stateGraph) != std::string::npos);
            }
        }
    }
}

void StateEditing()
{
    using namespace toy::kit::character;
    using namespace character_designer::states;
    CharacterData c;
    c.role = CharacterRole::NPC;
    c.id = "Watcher";
    c.model = "Watcher.gltf";
    auto& b = c.behavior;
    b.standard = {Routine::Lua, CombatTrigger::OnSight};
    b.script = "Scripts/Watch.lua";
    b.scriptParameters = {{"distance", 5}};
    CHECK(!Convert(b));
    b.standard.trigger = CombatTrigger::None;
    CHECK(Convert(b));
    auto& m = *b.machine;
    CHECK(Single(m) == Routine::Lua);
    Add(m, m.states.front());
    CHECK(!Single(m));
    m.states.back().parameters["distance"] = 8;
    CHECK(m.states.front().parameters.at("distance") == 5);
    CHECK(Replace(m, 1, "Watch", false));
    Add(m, {"Roam", "ToyKit.Wander", {}, {}});
    m.transitions = {{"Default", "Roam", "ToyKit.NoTarget", {}},
                     {"*", "Default", "ToyKit.HasTarget", {}},
                     {"Roam", "Default", "ToyKit.Elapsed", {{"seconds", 2}}}};
    CHECK(!Replace(m, 0, "Watch", false));
    CHECK(!Replace(m, 0, "0bad", false));
    CHECK(Replace(m, 0, "Look", false));
    CHECK(m.initial == "Look" && m.transitions[0].from == "Look" && m.transitions[1].to == "Look");
    CHECK(!Replace(m, 0, "", true));
    CHECK(!Replace(m, 0, "Roam", true));
    CHECK(Replace(m, 0, "Watch", true));
    CHECK(m.initial == "Watch" && m.transitions[2].to == "Watch");
    std::swap(m.transitions.front(), m.transitions.back());
    const auto saved = CharacterJson(c);
    const auto restored = ParseCharacter(saved);
    CHECK(restored.behavior.machine->transitions.front().args.at("seconds") == 2);
    CHECK(restored.behavior.machine->states.front().parameters.at("distance") == 8);
    CHECK(CharacterJson(restored) == saved);
}

void StateMachineDataContracts()
{
    using namespace toy::kit::character;
    namespace fs = std::filesystem;
    using Json = nlohmann::json;
    const auto root = fs::temp_directory_path() /
        ("ToyStates_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto project = root / "StateTest";
    const auto assets = project / "Assets";
    const auto directory = project / "Studio/Characters";
    fs::create_directories(assets);
    character_designer::SaveScript(assets, "Scripts/Watch.lua",
        "function onEnter(self) self.count = 1 end", nullptr);
    const auto rejects = [](auto operation) {
        try { operation(); }
        catch (const std::exception&) { return true; }
        return false;
    };

    CharacterData c;
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    c.hasCombat = false;
    const auto single = CharacterJson(c);
    CHECK(Json::parse(single).at("version") == 9);
    c.behavior.machine = StateMachineData{
        "Roam",
        {{"Roam", "ToyKit.Wander", {}, {{"radius", 3.5f}}},
         {"Watch", "ToyKit.Lua", "Scripts/Watch.lua", {{"noticeDistance", 8}}}},
        {{"Roam", "Watch", "ToyKit.TargetWithin", {{"distance", 6}}},
         {"Watch", "Roam", "ToyKit.TargetBeyond", {{"distance", 8}}},
         {"*", "Roam", "ToyKit.NoTarget", {}}}
    };
    {
        using character_designer::states::SameStructure;
        auto edited = c.behavior;
        edited.machine->states[1].parameters["noticeDistance"] = 4;
        edited.machine->transitions[0].args["distance"] = 5;
        CHECK(SameStructure(c.behavior, edited));
        edited.machine->states[1].script = "Scripts/Other.lua";
        CHECK(!SameStructure(c.behavior, edited));
        edited = c.behavior;
        std::swap(edited.machine->transitions[0], edited.machine->transitions[1]);
        CHECK(!SameStructure(c.behavior, edited));
        edited.machine.reset();
        CHECK(!SameStructure(c.behavior, edited));
    }
    const auto encoded = CharacterJson(c);
    const auto json = Json::parse(encoded);
    CHECK(json.at("version") == 10 && !json["behavior"].contains("routine"));
    CHECK(CharacterJson(ParseCharacter(encoded)) == encoded);
    SaveCharacter(directory, c, false);
    auto restored = ReadCharacter(directory / "Guide.json");
    CHECK(CharacterJson(restored) == encoded);
    const auto code = character_designer::CharacterCpp(restored);
    CHECK(code.find("machine.emplace()") != std::string::npos);
    CHECK(code.find("\"noticeDistance\", 8.0f") != std::string::npos);
    CHECK(code.find("ToyKit.TargetWithin") < code.find("ToyKit.TargetBeyond"));
    CHECK(code.find("standard.routine") == std::string::npos);
    auto invalid = [&](auto change) {
        auto data = json;
        change(data["behavior"]);
        CHECK(rejects([&] { ParseCharacter(data.dump()); }));
    };
    invalid([](auto& b) { b["states"][1]["id"] = "Roam"; });
    invalid([](auto& b) { b["initial"] = "Unknown"; });
    invalid([](auto& b) { b["transitions"][0]["to"] = "Unknown"; });
    invalid([](auto& b) { b["transitions"][0]["from"] = "Watch"; });
    invalid([](auto& b) { b["transitions"][0]["args"]["distance"] = true; });
    invalid([](auto& b) { b["states"][1]["script"] = "Scripts/../Watch.lua"; });
    invalid([](auto& b) { b["routine"] = "Idle"; });
    auto enemy = json;
    enemy["role"] = "Enemy";
    CHECK(rejects([&] { ParseCharacter(enemy.dump()); }));
    auto& registry = NPCRegistry::ForGame("StateTest");
    CHECK(&registry == &NPCRegistry::ForAssets(assets / ""));
    CHECK(ValidateNPCStates(c, assets, registry).empty());

    CharacterData hero;
    hero.id = "Hero";
    hero.model = "Hero.gltf";
    hero.role = CharacterRole::Player;
    CHECK(character_designer::states::Convert(hero.behavior, true));
    auto& playerStates = *hero.behavior.machine;
    CHECK(character_designer::states::Single(playerStates, true) == Routine::Idle);
    character_designer::SaveScript(assets, "Scripts/Input.lua", character_designer::PlayerScriptTemplate(), nullptr);
    character_designer::states::Add(playerStates, {"Battle", "ToyKit.Lua", "Scripts/Input.lua", {}});
    character_designer::states::Add(playerStates, {"Dead", "ToyKit.Inactive", {}, {}});
    playerStates.transitions = {{"Field", "Battle", "ToyKit.TargetLocked", {}},
                                {"Battle", "Field", "ToyKit.TargetReleased", {}},
                                {"*", "Dead", "ToyKit.Defeated", {}}};
    auto& controls = CharacterStateRegistry::ForGame("StateTest", CharacterRole::Player);
    CHECK(&controls != &registry && ValidateCharacterStates(hero, assets, controls).empty());
    CHECK(rejects([&] { ValidateCharacterStates(hero, assets, registry); }));
    CHECK(rejects([&] { controls.behaviors.Get("ToyKit.Wander"); }));
    CHECK(rejects([&] { registry.behaviors.Get("ToyKit.Player"); }));
    SaveCharacter(directory, hero, false);
    auto player = ReadCharacter(directory / "Hero.json");
    CHECK(CharacterJson(player) == CharacterJson(hero));
    CHECK(character_designer::CharacterCpp(player).find("ToyKit.TargetLocked") != std::string::npos);
    playerStates.states.front().behavior = "ToyKit.Wander";
    CHECK(rejects([&] { SaveCharacter(directory, hero, true); }));
    CHECK(CharacterJson(ReadCharacter(directory / "Hero.json")) == CharacterJson(player));
    auto rejectBuild = [&](auto change) {
        auto copy = c;
        change(copy);
        CHECK(rejects([&] { BuildNPCStates(copy, nullptr, assets, registry); }));
    };
    rejectBuild([](auto& n) { n.behavior.machine->states[1].script = "Scripts/Missing.lua"; });
    rejectBuild([](auto& n) { n.behavior.machine->states[0].parameters["radius"] = -1; });
    rejectBuild([](auto& n) { n.behavior.machine->transitions[0].args.clear(); });
    rejectBuild([](auto& n) { n.behavior.machine->transitions[0].condition = "Custom.Missing"; });
    rejectBuild([](auto& n) { n.motions.wander = -1; });
    auto warnings = c;
    warnings.behavior.machine->states.push_back({"Unused", "ToyKit.Idle", {}, {}});
    warnings.behavior.machine->transitions.push_back(warnings.behavior.machine->transitions.front());
    CHECK(ValidateNPCStates(warnings, assets, registry).size() == 2);

    auto& machine = *restored.behavior.machine;
    machine.states[0] = {"Roam", "Demo.Wait", {}, {}};
    machine.transitions = {{"*", "Watch", "Demo.Alarm", {}}};
    auto unresolved = ParseCharacter(CharacterJson(restored));
    CHECK(unresolved.behavior.machine->states[0].behavior == "Demo.Wait");
    CHECK(rejects([&] { SaveCharacter(directory, unresolved, true); }));
    CHECK(CharacterJson(ReadCharacter(directory / "Guide.json")) == encoded);
    registry.behaviors.Add("Demo.Wait", {"Wait", {}, {}, [](const auto&, const auto&, const auto&) {
        return std::make_unique<IBehavior>();
    }});
    registry.conditions.Add("Demo.Alarm", {"Alarm", {}, [](const auto&) {
        return [](const AgentContext&) { return true; };
    }, true});
    CHECK(rejects([&] { registry.conditions.Add("Demo.Alarm", registry.conditions.Get("Demo.Alarm")); }));
    CHECK(rejects([&] { BuildNPCStates(restored, nullptr, assets, NPCRegistry::ForGame("Other")); }));
    toy::Application app;
    Agent<Body> agent(&app, BuildNPCStates(restored, nullptr, assets, registry, true));
    agent.Update(.1f);
    CHECK(agent.States()->Current() == "Watch");
    auto* lua = dynamic_cast<LuaBehavior*>(agent.GetBehavior());
    CHECK(lua && lua->IsReady() && lua->PreviewLog());
    agent.Stop();
    machine.transitions[0].from = "Roam";
    CHECK(rejects([&] { BuildNPCStates(restored, nullptr, assets, registry); }));
    c.behavior.machine.reset();
    CHECK(CharacterJson(c) == single);
    fs::remove_all(root);
}

void MixedAgentStates()
{
    using namespace toy::kit::character;
    namespace fs = std::filesystem;
    namespace designer = character_designer;
    const auto assets = fs::temp_directory_path() /
        ("ToyWatch_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(assets));
    const std::string path = "Scripts/Watch.lua";
    const std::string watch = R"lua(
        parameters = { radius = 1 }
        function onStart(self)
            self.visits = 0
            self.exits = 0
            assert(not self.pressed and not self.jump and not self.hitStop and not self.playSound)
            self.startedWithTarget = self:distanceToTarget() ~= nil
        end
        function onEnter(self)
            self.visits = self.visits + 1
            self.wide = parameters.radius > 4
            self:playAnimation(self.idleClip)
        end
        function onUpdate(self, dt)
            self.sees = self:distanceToTarget() ~= nil
            if self.sees then self:lookAtTarget() end
        end
        function onExit(self) self.exits = self.exits + 1 end
    )lua";
    toy::Application app;
    CharacterData c;
    c.role = CharacterRole::NPC;
    c.behavior.wanderRadius = 5;
    c.motions.idle = 0;
    c.motions.wander = 1;
    auto target = std::make_unique<Body>(app);
    auto makeWatch = [&](float radius) {
        auto script = std::make_unique<LuaBehavior>(assets / path);
        script->SetNPCMotions(0, 1);
        script->SetParameters({{"radius", radius}});
        script->EnablePreview();
        return script;
    };
    AgentStateBuilder states("Roam");
    states.SetTarget(target->GetTargetHandle());
    states.AddState("Roam", BuildNPCBehavior(c, Routine::Wander, nullptr));
    auto script = makeWatch(8);
    auto* lua = script.get();
    states.AddState("Watch", std::move(script));
    states.AddTransition("Watch", "Roam", [](const AgentContext& ctx) { return !ctx.Target(); }, "lost");
    Agent<Body> agent(&app, AgentPlacement{Vector3(10, 0, 0)}, std::move(states));
    auto& controller = *agent.States();
    auto transition = [&](const char* id) {
        CHECK(controller.RequestState(id));
        agent.Update(.1f);
    };
    auto field = [](const LuaBehavior& behavior, std::string name, std::string value) {
        const auto fields = behavior.InspectSelf();
        return std::ranges::find(fields, std::pair(name, value)) != fields.end();
    };

    agent.Update(2.1f); // 待機終了を予約
    transition("Watch"); // 未作成。元の Wander にも更新を渡す
    CHECK(controller.Current() == "Roam" && !controller.TransitionError().empty());
    CHECK(agent.GetBody().blends.back() == 1);
    const std::string broken = "function onEnter(";
    designer::SaveScript(assets, path, broken, nullptr);
    transition("Watch");
    CHECK(controller.Current() == "Roam" && controller.History().empty());
    const auto before = agent.GetBody().GetPosition();
    designer::SaveScript(assets, path, watch, &broken);
    transition("Watch");
    CHECK(controller.Current() == "Watch" && controller.TransitionError().empty());
    CHECK(field(*lua, "startedWithTarget", "true") && field(*lua, "wide", "true"));
    CHECK(field(*lua, "visits", "1"));

    AgentStateBuilder separate("Watch");
    separate.AddState("Watch", makeWatch(2));
    Agent<Body> other(&app, std::move(separate));
    auto& second = *dynamic_cast<LuaBehavior*>(other.GetBehavior());
    CHECK(field(second, "wide", "false") && field(second, "startedWithTarget", "false"));

    target.reset();
    agent.Update(.1f);
    CHECK(field(*lua, "sees", "false") && controller.Pending() == "Roam");
    const auto count = agent.GetBody().blends.size();
    agent.Update(.1f);
    CHECK(controller.Current() == "Roam" && field(*lua, "exits", "1"));
    CHECK(agent.GetBody().blends.size() == count + 1 && agent.GetBody().blends.back() == 1);
    agent.Update(3.1f);
    const auto end = agent.GetBody().GetPosition();
    CHECK(std::abs(GetDistanceXZ(agent.GetBody(), Vector3(10, 0, 0)) - 5) < .001f);
    CHECK((before.x - 10) * (end.x - 10) + before.z * end.z > 0);
    CHECK(std::abs((before.x - 10) * end.z - before.z * (end.x - 10)) < .001f);

    controller.Context().SetTarget(other.GetBody().GetTargetHandle());
    transition("Watch");
    CHECK(field(*lua, "visits", "2") && field(*lua, "sees", "true"));
    CHECK(field(second, "visits", "1") && field(second, "exits", "0"));
    const auto history = controller.History().size();
    const auto elapsed = controller.Elapsed();
    designer::SaveScript(assets, path, broken, &watch);
    CHECK(lua->PreviewChanged() && !lua->ReloadNPC());
    CHECK(lua->IsReady() && !lua->ReloadError().empty() && field(*lua, "visits", "2"));
    CHECK(controller.Elapsed() == elapsed && controller.History().size() == history);
    const std::string fail = "function onEnter(self) error('entry failed') end";
    designer::SaveScript(assets, path, fail, &broken);
    AgentStateBuilder failed("Watch");
    failed.AddState("Watch", makeWatch(3));
    Agent<Body> recovering(&app, std::move(failed));
    auto& stopped = *dynamic_cast<LuaBehavior*>(recovering.GetBehavior());
    CHECK(!stopped.IsReady() && stopped.LastError().find("entry failed") != std::string::npos);
    CHECK(!lua->ReloadNPC() && lua->IsReady() && field(*lua, "visits", "2"));
    CHECK(lua->ReloadError().find("entry failed") != std::string::npos);
    const std::string fixed = "function onEnter(self) self.fixed = true end";
    designer::SaveScript(assets, path, fixed, &fail);
    CHECK(stopped.ReloadNPC() && stopped.IsReady() && field(stopped, "fixed", "true"));
    recovering.Stop();
    CHECK(lua->ReloadNPC() && field(*lua, "fixed", "true"));
    CHECK(controller.History().size() == history && controller.Elapsed() == elapsed);
    transition("Roam");
    designer::SaveScript(assets, path, watch, &fixed);
    CHECK(stopped.ReloadNPC() && stopped.IsReady() && field(stopped, "fixed", "true"));
    recovering.Stop();
    CHECK(lua->ReloadNPC() && field(*lua, "fixed", "true"));
    transition("Watch");
    CHECK(field(*lua, "visits", "1"));
    agent.Stop();
    CHECK(field(*lua, "exits", "1"));
    other.Stop();
    fs::remove_all(assets);
}

void NPCScripts()
{
    using namespace toy::kit::character;
    namespace fs = std::filesystem;
    namespace designer = character_designer;
    const auto assets = fs::temp_directory_path() / ("ToyLua_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(assets));
    const std::string path = "Scripts/NPC/Follow.lua";
    const auto source = designer::NPCScriptTemplate();
    CHECK(designer::ScriptDefaults(source).at("speed") == 2);
    CHECK(designer::ScriptDefaults("-- test\nparameters={ x=-1.5, -- y\n y=2e1, }").at("x") == -1.5f);
    CHECK(designer::ScriptDefaults("parameters={ x=1+2 }").empty());
    CHECK(designer::ScriptDefaults("parameters={ speed=run() }").empty());
    CHECK(designer::ListScripts(assets).empty());
    designer::SaveScript(assets, path, source, nullptr);
    CHECK(designer::ListScripts(assets) == std::vector<std::string>{path});
    CHECK(designer::ReadScript(assets, path) == source);
    const auto rejects = [](auto operation) {
        try { operation(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    CHECK(rejects([&] { designer::SaveScript(assets, path, "overwrite", nullptr); }));

    CharacterData c;
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    c.hasCombat = false;
    c.motions.idle = 0;
    c.motions.wander = 1;
    c.behavior.standard.routine = Routine::Lua;
    c.behavior.script = path;
    SaveCharacter(assets / "Characters", c, false);
    const auto saved = ReadCharacter(assets / "Characters/Guide.json");
    CHECK(saved.behavior.standard.routine == Routine::Lua && saved.behavior.script == path);
    CHECK(designer::CharacterCpp(saved).find("c.behavior.script = \"Scripts/NPC/Follow.lua\"") != std::string::npos);
    for (const char* invalid : {"", "/abs.lua", "Scripts/../x.lua", "Scripts/dir\\x.lua",
                                "Scripts//x.lua", "Scripts/a.txt", "Scripts/./a.lua"})
    {
        c.behavior.script = invalid;
        CHECK(rejects([&] { ParseCharacter(CharacterJson(c)); }));
    }
    c.behavior.script = path;
    c.role = CharacterRole::Enemy;
    CHECK(rejects([&] { ParseCharacter(CharacterJson(c)); }));
    c.behavior.standard.routine = Routine::Idle;
    CHECK(!nlohmann::json::parse(CharacterJson(c))["behavior"].contains("script"));

    toy::Application app;
    Body body(app);
    body.SetPosition(Vector3::Zero);
    auto target = std::make_unique<Body>(app);
    target->SetPosition(Vector3(0, 0, 5));
    auto customized = saved;
    customized.behavior.scriptParameters["speed"] = 1.25f;
    auto restored = ParseCharacter(CharacterJson(customized));
    CHECK(restored.behavior.scriptParameters == customized.behavior.scriptParameters);
    CHECK(designer::CharacterCpp(restored).find("scriptParameters[\"speed\"] = 1.25f") != std::string::npos);
    auto invalidParams = nlohmann::json::parse(CharacterJson(customized));
    invalidParams["behavior"]["parameters"]["speed"] = "fast";
    CHECK(rejects([&] { ParseCharacter(invalidParams.dump()); }));
    const auto& entries = LuaBehavior::StandardAPI().Entries();
    CHECK(std::ranges::count_if(entries, [](const auto& entry) {
        return entry.kind == LuaAPIRegistry::Kind::Function;
    }) == 20);
    const std::string extension = "Scripts/Extension.lua";
    LuaAPIRegistry api;
    int calls = 0;
    api.Add("score", {"name", "points", "bonus"}, "score", "onStart", "self.game:score('A', 3, true)",
            [&](const std::string& name, int points, bool bonus) {
                ++calls;
                if (points < 0) throw std::invalid_argument("negative points");
                return name + std::to_string(points * (bonus ? 2 : 1));
            });
    CHECK(rejects([&] { api.Add("score", {}, "duplicate", "", "", [] {}); }));
    CHECK(rejects([&] { api.AliasOnSelf("jump"); }));
    CHECK(rejects([&] { api.AliasOnSelf("unknown"); }));
    CHECK(rejects([&] { api.Add("end", {}, "keyword", "", "", [] {}); }));
    CHECK(api.Entries().front().signature == "self.game:score(name: string, points: integer, bonus: boolean) -> string");
    const std::string demo = "function onStart(self) self.result=self.game:score('A',3.0,true) end";
    designer::SaveScript(assets, extension, demo, nullptr);
    LuaBehavior example(assets / extension, api);
    example.OnStart(body);
    CHECK(example.IsReady() && calls == 1);
    const auto fields = example.InspectSelf();
    CHECK(std::ranges::find(fields, std::pair<std::string, std::string>{"result", "A6"}) !=
          fields.end());
    LuaBehavior isolated(assets / extension);
    isolated.OnStart(body);
    CHECK(!isolated.IsReady() && calls == 1);
    auto exercise = [&](const std::string& code, const char* message) {
        const auto old = designer::ReadScript(assets, extension);
        designer::SaveScript(assets, extension, code, &old);
        example.OnStart(body);
        if (example.IsReady()) example.OnUpdate(body, .1f);
        CHECK(!example.IsReady() && example.LastError().find(message) != std::string::npos);
    };
    exercise("function onUpdate(self) self.game:score('A',3,true) end", "requires onStart");
    exercise("function onStart(self) self.game:score('A',3.5,true) end", "expected integer");
    exercise("function onStart(self) self.game:score('A',3) end", "expected self.game:score");
    CHECK(calls == 1);
    exercise("function onStart(self) self.game:score('A',-1,true) end", "negative points");
    CHECK(calls == 2);

    Body slower(app);
    slower.SetPosition(Vector3::Zero);
    auto other = BuildNPCBehavior(restored, Routine::Lua, target.get(), assets);
    other->OnStart(slower);
    other->OnUpdate(slower, 1.f);
    CHECK(std::abs(slower.GetPosition().z - 1.25f) < .001f);

    auto behavior = BuildNPCBehavior(saved, Routine::Lua, target.get(), assets);
    auto* lua = dynamic_cast<LuaBehavior*>(behavior.get());
    CHECK(lua);
    CHECK(!lua->PreviewLog());
    lua->EnablePreview();
    lua->OnStart(body);
    CHECK(lua->IsReady());
    lua->OnUpdate(body, 1.f);
    CHECK(std::abs(body.GetPosition().z - 2) < .001f);
    lua->OnUpdate(body, 1.f);
    CHECK(std::abs(body.GetPosition().z - 3) < .001f);
    const std::string watching = R"lua(
        print("load")
        function onStart(self)
            self.state = "waiting"
            self.count = 0
            self.visible = true
            print("start", self.idleClip)
        end
        function onUpdate(self, dt)
            self.count = self.count + 1
            self.state = "walking"
            self:moveForward(1)
        end
    )lua";
    designer::SaveScript(assets, path, watching, &source);
    auto& log = *lua->PreviewLog();
    log.Clear();
    CHECK(lua->ReloadNPC());
    CHECK(log.Lines().at(0) == "load" && log.Lines().at(1) == "start\t0");
    CHECK(std::abs(body.GetPosition().z - 3) < .001f);
    auto has = [&](const std::string& key, const std::string& value) {
        const auto fields = lua->InspectSelf();
        return std::ranges::find(fields, std::pair(key, value)) != fields.end();
    };
    CHECK(has("state", "waiting") && has("visible", "true") && has("count", "0"));
    lua->OnUpdate(body, 0.5f);
    CHECK(has("state", "walking") && has("count", "1") && lua->MoveSpeed() == 1);
    const std::string syntax = "function broken(";
    designer::SaveScript(assets, path, syntax, &watching);
    CHECK(!lua->ReloadNPC() && lua->IsReady() && !lua->ReloadError().empty());
    const std::string failedStart = "function onStart(self) error('start failed') end";
    designer::SaveScript(assets, path, failedStart, &syntax);
    CHECK(!lua->ReloadNPC() && lua->IsReady());
    CHECK(lua->ReloadError().find("start failed") != std::string::npos);
    lua->OnUpdate(body, 0.5f);
    CHECK(has("count", "2") && std::abs(body.GetPosition().z - 4) < .001f);
    CHECK(!lua->ReloadError().empty());
    const std::string failedUpdate = "function onUpdate(self) self:moveForward(5); error('update failed') end";
    designer::SaveScript(assets, path, failedUpdate, &failedStart);
    CHECK(lua->ReloadNPC() && lua->ReloadError().empty());
    lua->OnUpdate(body, 1.f);
    CHECK(!lua->IsReady() && lua->LastError().find("stack traceback") != std::string::npos);
    CHECK(has("idleClip", "0"));
    CHECK(log.Lines().back().find("update failed") != std::string::npos);
    CHECK(std::abs(body.GetPosition().z - 4) < .001f);
    designer::SaveScript(assets, path, source, &failedUpdate);
    CHECK(lua->ReloadNPC() && lua->IsReady());
    log.Clear();
    for (int i = 0; i < 220; ++i) log.Append(std::to_string(i));
    CHECK(log.Lines().size() == 200 && log.Lines().front() == "20");
    log.Append(std::string(1023, 'x') + "あ");
    CHECK(log.Lines().back() == std::string(1023, 'x') + "...");
    body.SetPosition(Vector3(0, 0, 3));
    target.reset();
    lua->OnUpdate(body, 1.f);
    CHECK(lua->IsReady() && std::abs(body.GetPosition().z - 3) < .001f);

    const std::string bad = "function onUpdate(";
    designer::SaveScript(assets, path, bad, &source);
    CHECK(rejects([&] { designer::SaveScript(assets, path, source, &source); }));
    lua->OnStart(body);
    CHECK(!lua->IsReady() && lua->LastError().find("Follow.lua") != std::string::npos);
    const std::string module = "return {}";
    designer::SaveScript(assets, path, module, &bad);
    lua->OnStart(body);
    CHECK(!lua->IsReady());
    const std::string entry = "local data = require('Settings')\nfunction onUpdate(self, dt) end";
    designer::SaveScript(assets, path, entry, &module);
    CHECK(lua->PreviewChanged());
    CHECK(!lua->ReloadNPC());
    CHECK(!lua->PreviewChanged());
    const std::string settings = "Scripts/NPC/Settings.lua";
    const std::string value = "return {1}";
    designer::SaveScript(assets, settings, value, nullptr);
    CHECK(lua->PreviewChanged());
    CHECK(lua->ReloadNPC());
    CHECK(!lua->PreviewChanged());
    designer::SaveScript(assets, settings, "return {2}", &value);
    CHECK(lua->PreviewChanged());
    CHECK(lua->ReloadNPC());
    designer::SaveScript(assets, path, source, &entry);
    lua->OnStart(body);
    CHECK(lua->IsReady());
    fs::remove_all(assets);
    lua->OnStart(body);
    CHECK(!lua->IsReady());
}

void NPCRoutines()
{
    using namespace toy::kit::character;
    CharacterData c;
    c.id = "Villager";
    c.model = "Villager.gltf";
    c.role = CharacterRole::NPC;
    c.hasCombat = false;
    c.motions.idle = 0;
    c.motions.flee = 1;
    c.motions.wander = 2;
    c.motions.chase = 3;
    c.behavior.wanderRadius = 3;
    c.behavior.chase.moveSpeed = 2;
    c.behavior.chase.stopRange = 1;
    CHECK(!BuildNPCBehavior(c, Routine::Idle, nullptr));
    CHECK(dynamic_cast<FleeBehavior*>(BuildNPCBehavior(c, Routine::Flee, nullptr).get()));

    toy::Application app;
    Body walker(app);
    const Vector3 home(12, 0, 9);
    walker.SetPosition(home);
    c.behavior.standard.routine = Routine::Wander;
    auto data = ParseCharacter(CharacterJson(c));
    auto wander = BuildNPCBehavior(data, data.behavior.standard.routine, nullptr);
    CHECK(wander);
    wander->OnStart(walker);
    wander->OnUpdate(walker, 2.0f);
    wander->OnUpdate(walker, 3.0f);
    CHECK(std::abs(GetDistanceXZ(walker, home) - 3.0f) < 0.001f);
    wander->OnUpdate(walker, 0.1f);
    CHECK(walker.blends == std::vector<int>({0, 2, 0}));

    Body follower(app), target(app);
    follower.SetupSensor(90, 10, EnemyVisionFilter(EnemyTargeting::Fixed), false, 2);
    target.SetPosition(Vector3(0, 0, 5));
    target.AddCollider(0, toy::C_BODY | toy::C_PLAYER_TEAM, 5);
    c.behavior.standard.routine = Routine::Chase;
    auto json = nlohmann::json::parse(CharacterJson(c));
    data = ParseCharacter(json.dump());
    CHECK(ValidMotions(data, 4) && !ValidMotions(data, 3));
    auto chase = BuildNPCBehavior(data, data.behavior.standard.routine, &target);
    CHECK(chase);
    chase->OnStart(follower);
    follower.Scan();
    chase->OnUpdate(follower, 0.1f);
    chase->OnUpdate(follower, 1.0f);
    CHECK(follower.GetPosition().z == 2 && follower.blends.back() == 3);
    CHECK(!MakeNPCDesc(data).enableAttackCollider);
    const auto code = character_designer::CharacterCpp(data);
    CHECK(code.find("Routine::Chase") != std::string::npos);
    CHECK(code.find("c.behavior.chase.moveSpeed") != std::string::npos);
    CHECK(code.find("c.motions.wander") != std::string::npos);
    CHECK(code.find("c.motions.chase") != std::string::npos);

    json["role"] = "Enemy";
    json["behavior"]["routine"] = "Chase";
    bool rejected = false;
    try { ParseCharacter(json.dump()); }
    catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected);
}
} // namespace

void RunCharacterDesignerTests()
{
    MarkerEditing();
    CharacterFileFormat();
    PlayerCameraSettings();
    BehaviorDataRoundTrip();
    NPCRoutines();
    LuaEditing();
    ProjectCharacterRoundTrip();
    StateEditing();
    StateMachineDataContracts();
    MixedAgentStates();
    NPCScripts();
}
} // namespace tests
