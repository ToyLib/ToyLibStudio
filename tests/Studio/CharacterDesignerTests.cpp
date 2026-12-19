#include "KitBehavior/FleeBehavior.h"
#include "TestSupport.h"
#include "KitScript/LuaBehavior.h"
#include <SDL3/SDL.h>
#include "CharacterDesigner/Project.h"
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
    source.Check(LuaTemplate());
    CHECK(source.error.empty());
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

} // namespace

void RunCharacterDesignerTests()
{
    MarkerEditing();
    CharacterFileFormat();
    PlayerCameraSettings();
    BehaviorDataRoundTrip();
    LuaEditing();
    ProjectCharacterRoundTrip();
}
} // namespace tests
