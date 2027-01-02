#include "KitCharacter/Definition/ColliderLimits.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "../../Game/ProjectData.h"
#include "KitGameplay/Projectile/ProjectileDesc.h"
#include "KitScript/LuaEngine.h"
#include <limits>
#include "TestSupport.h"
#include <SDL3/SDL.h>
#include "CharacterDesigner/Project.h"
#include "CharacterDesigner/ParametersPanel.h"
#include "CharacterDesigner/SkillPanel.h"
#include "CharacterDesigner/BehaviorLua.h"
#include "GearUI/LuaEditorStyle.h"
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include "CharacterDesigner/BehaviorDesigner.h"
#include <chrono>
#include "CharacterDesigner/MarkerPanel.h"
#include "TestBody.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/Combat/CharacterCombat.h"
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
    CharacterDesc c;
    c.stateGraph = "Idle";
    CHECK(!c.combat && !c.player);
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    CHECK(!nlohmann::json::parse(CharacterJson(c)).contains("markers"));
    c.markers.push_back({"Head", {0, 2.5f, 1}});
    const auto saved = nlohmann::json::parse(CharacterJson(c));
    CHECK(!saved.contains("combat"));
    const auto npc = ParseCharacter(saved.dump());
    CHECK(!npc.combat.has_value());
    const auto body = MakeCharacterCreateInfo(npc);
    CHECK(body.markers.size() == 1 && body.markers.front().id == "Head");
    CHECK(body.markers.front().position[1] == 2.5f);
    toy::Application app;
    Body actor(app);
    actor.SetScale(2.f);
    actor.SetPosition(Vector3(5, 1, 0));
    actor.SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    CHECK((actor.LocalToWorldPoint(Vector3(0, 2.5f, 1)) - Vector3(5, 6, -2)).Length() < .001f);
    CHECK(saved.at("version") == 17);
    CHECK(CharacterJson(ParseCharacter(saved.dump())) == CharacterJson(c));

    auto rejected = [](const nlohmann::json& data) {
        try
        {
            ParseCharacter(data.dump());
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    auto bad = saved;
    for (const auto* group : {"body", "vision", "appearance"})
    {
        bad = saved;
        bad[group] = nullptr;
        CHECK(rejected(bad));
    }
    const nlohmann::json oldAppearance = {
        {"toon", true}, {"contour", 1.01f},
        {"candidateTexture", "Definitions/Textures/UI/candidate.png"},
        {"lockedTexture", "Definitions/Textures/UI/lockon.png"},
        {"fitToGroundPlane", true},
        {"font", "Font/test.ttf"}, {"fontSize", 26}, {"nameColor", {1, 1, 1}}, {"nameOutline", true},
        {"nameMaxDistance", 30}, {"nameFadeDistance", 5}, {"useSceneNameBoard", true}, {"showHpOnNameBoard", true}
    };
    for (const auto& [key, value] : oldAppearance.items())
    {
        CHECK(!saved.at("appearance").contains(key));
        bad = saved;
        bad["appearance"][key] = value;
        CHECK(rejected(bad));
    }
    bad = saved;
    bad["body"]["scale"] = {1, 1, 1, 1};
    CHECK(rejected(bad));
    bad = saved;
    bad["vision"]["requireLOS"] = 0;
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
    for (int version : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18})
    {
        auto data = saved;
        data["version"] = version;
        CHECK(rejected(data));
    }
    for (const auto* key : {"version", "turnSpeedDegPerSec", "enableGroundPose", "footstepVolume", "footstepSound"})
    {
        auto data = saved;
        data.erase(key);
        CHECK(rejected(data));
    }
    auto assigned = saved;
    assigned.erase("stateGraph");
    auto unresolved = ParseCharacter(assigned.dump());
    CHECK(unresolved.stateGraph.empty());
    try
    {
        toy::kit::runtime::CharacterRegistry{}.GraphId(unresolved);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    assigned["stateGraph"] = "";
    CHECK(rejected(assigned));
    auto data = saved;
    data["motions"].erase("wander");
    data["motions"].erase("walk");
    CHECK(rejected(data));

    c.role = CharacterRole::Enemy;
    c.combat.emplace();
    CHECK(!saved.contains("parameters"));
    auto named = c;
    named.parameters = {{"hp", 0}, {"強さ", -1}, {"low", std::numeric_limits<int>::min()},
                        {"high", std::numeric_limits<int>::max()}};
    named.combat->hitParameters = named.parameters;
    const auto encoded = CharacterJson(named);
    const auto decoded = ParseCharacter(encoded);
    CHECK(decoded == named);
    auto edited = decoded;
    edited.combat.reset();
    CHECK(edited != decoded);
    edited.combat = decoded.combat;
    CHECK(edited == decoded);
    CHECK(decoded.parameters == named.parameters);
    CHECK(decoded.combat->hitParameters == named.parameters);
    CHECK(MakeCharacterCreateInfo(decoded).hitParameters == named.parameters);
    CHECK(CharacterJson(decoded) == encoded);
    CHECK(MakeCharacterCreateInfo(decoded).parameters == named.parameters);
    auto malformed = saved;
    malformed["parameters"] = nlohmann::json::array();
    CHECK(rejected(malformed));
    for (const auto& value : nlohmann::json::array({true, "1", 1.0, 2147483648LL, -2147483649LL, nullptr}))
    {
        malformed["parameters"] = {{"value", value}};
        CHECK(rejected(malformed));
        auto invalidHit = nlohmann::json::parse(encoded);
        invalidHit["combat"]["hitParameters"]["value"] = value;
        CHECK(rejected(invalidHit));
    }
    // 作品のキーは両方の名前付き領域で自由に使える。旧配置は保存前に拒否する。
    const auto valid = nlohmann::json::parse(encoded);
    for (const auto* key : {"hp", "maxHp", "damage", "attackDamage", "despawnOnDeath", "hitParameters"})
    {
        auto misplaced = valid;
        misplaced[key] = 1;
        CHECK(rejected(misplaced));
        named.parameters.SetInt(key, -1);
        named.combat->hitParameters.SetInt(key, 0);
    }
    const auto roundTrip = ParseCharacter(CharacterJson(named));
    CHECK(roundTrip.parameters == named.parameters);
    CHECK(roundTrip.combat->hitParameters == named.combat->hitParameters);
    for (const auto* key : {"hp", "maxHp", "despawnOnDeath", "damage", "attackDamage", "parameters",
                            "enabled", "style", "personality", "disengage", "approachOnAttack", "maxApproach"})
    {
        auto invalid = valid;
        invalid["combat"][key] = 1;
        CHECK(rejected(invalid));
    }
    for (const auto& value : {nlohmann::json(nullptr), nlohmann::json(false), nlohmann::json::array()})
    {
        auto invalid = valid;
        invalid["combat"] = value;
        CHECK(rejected(invalid));
    }
    for (const auto* key : {"hitboxes", "knockback"})
    {
        auto missing = valid;
        missing["combat"].erase(key);
        CHECK(CharacterJson(ParseCharacter(missing.dump())) == encoded);
        missing["combat"][key] = nlohmann::json::object();
        CHECK(rejected(missing));
    }
}

// 戦闘を省略しても作品が定義した個体値は保存される。
void NonCombatPlayerParameters()
{
    using namespace toy::kit::character;
    CharacterDesc player;
    player.id = "Hero";
    player.model = "Hero.gltf";
    player.role = CharacterRole::Player;
    player.parameters.SetInt("maxHp", 73);
    const auto direct = MakePlayerCreateInfo(player);
    const auto saved = MakePlayerCreateInfo(ParseCharacter(CharacterJson(player)));
    CHECK(direct.hitboxes.empty() && saved.hitboxes.empty());
    CHECK(direct.parameters.GetInt("maxHp") == 73);
    CHECK(saved.parameters == direct.parameters);
}

void PlayerOverrides()
{
    using namespace toy::kit::character;
    using character_designer::parameters::ChangeRole;
    CharacterDesc c;
    c.id = "Hero";
    c.model = "Hero.gltf";
    c.role = CharacterRole::Player;
    for (bool combat : {false, true})
    {
        if (combat)
        {
            c.combat.emplace();
        }
        c.player.reset();
        const auto input = nlohmann::json::parse(CharacterJson(c));
        CHECK(!input.contains("player"));
        const auto omitted = ParseCharacter(input.dump());
        CHECK(!omitted.player && MakePlayerCreateInfo(omitted).enableLockOnCombat == combat);
        ImGui::NewFrame();
        ImGui::Begin("Player settings");
        c.sceneSlots = {{{"Attack.Hit", {{"amount", 19}}, 2}, {SourceKind::Self}}};
        const auto slots = c.sceneSlots;
        character_designer::parameters::SceneSlots(c, EventRegistry{}, {});
        CHECK(c.sceneSlots == slots);
        c.sceneSlots.clear();
        character_designer::parameters::Player(c);
        ImGui::End();
        ImGui::Render();
        CHECK(!c.player);

        auto empty = input;
        empty["player"] = nlohmann::json::object();
        const auto defaults = ParseCharacter(empty.dump());
        CHECK(defaults.player && defaults.ResolveLockOn() == combat);
        CHECK(!nlohmann::json::parse(CharacterJson(defaults)).at("player").contains("lockOn"));
        for (auto mode : {std::optional<bool>{}, std::optional<bool>{false}, std::optional<bool>{true}})
        {
            auto& control = c.player.emplace();
            control.lockOn = mode;
            control.breakDistance = 23;
            control.lostGraceSec = 0;
            const auto saved = nlohmann::json::parse(CharacterJson(c));
            CHECK(saved.at("player").at("lockOn").contains("enabled") == mode.has_value());
            auto loaded = ParseCharacter(saved.dump());
            CHECK(loaded.player && loaded.player->lockOn == mode);
            for (const auto& body : {MakePlayerCreateInfo(c), MakePlayerCreateInfo(loaded)})
            {
                CHECK(body.enableLockOnCombat == mode.value_or(combat));
                CHECK(body.lockBreakDist == 23 && body.lockLostGraceSec == 0);
            }
            if (combat)
            {
                loaded.combat.reset();
            }
            else
            {
                loaded.combat.emplace();
            }
            CHECK(loaded.ResolveLockOn() == mode.value_or(!combat));
        }
    }
    ChangeRole(c, CharacterRole::NPC);
    CHECK(!c.player && !c.combat && !c.ResolveLockOn());
    c.motions.idle = 5;
    c.motions.run = 6;
    c.interaction.emplace();
    ChangeRole(c, CharacterRole::Player);
    CHECK(!c.interaction);
    CHECK(!c.player);
    CHECK(c.ResolveMotions().idle == 5 && c.ResolveMotions().run == 6);
    CHECK(c.ResolveMotions().lockOnMove == 6 && c.ResolveMotions().attack == 8);
    ChangeRole(c, CharacterRole::Enemy);
    CHECK(!c.player && c.combat);
    c.motions.chase = 12;
    c.motions.strafe = 14;
    ChangeRole(c, CharacterRole::Player);
    CHECK(c.ResolveMotions().run == 6 && c.ResolveMotions().lockOnMove == 14);
    CHECK(c.ResolveMotions().attack == c.motions.attack && c.ResolveLockOn());
}

void RoleEditing()
{
    using namespace character_designer;
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Small";
    c.model = "Small.gltf";
    c.role = CharacterRole::NPC;
    c.motions = {.idle = 1, .walk = 1, .run = 0, .wander = 1, .attack = 1, .hitReact = 1, .death = 0};
    c.motions.flee = c.motions.chase = 0;
    c.parameters.SetInt("score", 42);
    auto moving = c;
    moving.turnSpeedDegPerSec = 270.f;
    parameters::ChangeRole(moving, CharacterRole::Enemy);
    parameters::ChangeRole(moving, CharacterRole::Companion);
    CHECK(ParseCharacter(CharacterJson(moving)).turnSpeedDegPerSec == moving.turnSpeedDegPerSec);
    parameters::ChangeRole(moving, CharacterRole::NPC);
    CHECK(moving.UsesAgentMovement() && moving.turnSpeedDegPerSec == 270.f);
    parameters::ChangeRole(moving, CharacterRole::Player);
    CHECK(!moving.UsesAgentMovement() && moving.turnSpeedDegPerSec == 720.f);
    const auto original = CharacterJson(c);
    CHECK(MotionIssue(c, 2).empty());
    parameters::SetMelee(c, true);
    CHECK(!c.combat);
    parameters::ChangeRole(c, CharacterRole::Player);
    CHECK(!c.player && MotionIssue(c, 2).empty());
    // 非戦闘 Player では未使用。NPC に戻したときに明示 0 を復元する。
    c = ParseCharacter(CharacterJson(c));
    CHECK(c.motions.chase == 0 && c.motions.wander == 1);
    auto inactive = c;
    inactive.motions.attack = 99;
    CHECK(ParseCharacter(CharacterJson(inactive)) == inactive);
    CHECK(!MotionIssue(inactive, 2).empty() && !ValidMotions(inactive, 2));
    parameters::SetMelee(inactive, true);
    CHECK(!ValidMotions(inactive, 2) && !MotionIssue(inactive, 2).empty());
    c.player.emplace();
    c.motions.jump = 0;
    c.player->lockOn = false;
    parameters::ChangeRole(c, CharacterRole::Player);
    CHECK(c.player && c.ResolveMotions().jump == 0);
    parameters::SetMelee(c, true);
    CHECK(c.combat && !c.ResolveLockOn());
    CHECK(MotionIssue(c, 2).empty());
    CHECK(c.motions.attack == 1 && c.ResolveMotions().attack == 1);
    c.combat->hitParameters.SetInt("force", 7);
    parameters::ChangeRole(c, CharacterRole::Enemy);
    CHECK(!c.player && c.combat);
    parameters::SetMelee(c, false);
    parameters::ChangeRole(c, CharacterRole::Companion);
    CHECK(c.combat && c.combat->hitParameters.GetInt("force") == 7);
    parameters::ChangeRole(c, CharacterRole::NPC);
    CHECK(c.motions.jump == 0);
    c.motions.jump.reset();
    CHECK(!c.combat && MotionIssue(c, 2).empty() && CharacterJson(c) == original);
    parameters::ChangeRole(c, CharacterRole::Player);
    c.motions.jump = 2;
    CHECK(MotionIssue(c, 2).find("Jump (2)") != std::string::npos);
    c.motions.jump.reset();
    CHECK(MotionIssue(c, 2).empty() && c.ResolveMotions().jump == 1);
}

void PlayerCameraSettings()
{
    using namespace toy::kit::character;
    CharacterDesc player;
    player.stateGraph = "Idle";
    player.id = "Hero";
    player.model = "Hero.gltf";
    player.role = CharacterRole::Player;
    player.player.emplace();
    auto json = nlohmann::json::parse(CharacterJson(player));
    json["player"].erase("orbitWallCollision");
    json["player"].erase("followWallCollision");
    const auto defaults = MakePlayerCreateInfo(ParseCharacter(json.dump()));
    CHECK(defaults.orbitWallCollision && !defaults.followWallCollision);
    player.player->orbitDistanceScale = 1.1f;
    player.player->followDistance = 11.0f;
    player.player->followHeight = 5.5f;
    player.player->followTargetDistance = 11.0f;
    player.player->inheritFollowView = false;
    CHECK(ParseCharacter(CharacterJson(player)).player == player.player);
    for (bool orbit : {false, true})
    {
        for (bool follow : {false, true})
        {
            player.player->orbitWallCollision = orbit;
            player.player->followWallCollision = follow;
            const auto loaded = ParseCharacter(CharacterJson(player));
            const auto desc = MakePlayerCreateInfo(loaded);
            CHECK(desc.orbitWallCollision == orbit && desc.followWallCollision == follow);
        }
    }
}

void GraphAssignmentRoundTrip()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Scout";
    c.model = "Scout.gltf";
    c.role = CharacterRole::Enemy;
    c.combat.emplace();
    c.stateGraph = "Scout";
    const auto loaded = ParseCharacter(CharacterJson(c));
    CHECK(loaded.stateGraph == c.stateGraph);
}

void PresetSearch()
{
    using namespace character_designer;
    const Project project{std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"};
    BehaviorIndex index;
    index.Refresh(project.Paths(), project.CurrentEvents());
    const auto& actor = index.characters.at("Master");
    const auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), actor).registry;
    const auto& specs = registry.behaviors;
    const auto& shy = specs.at("ToyKit.Preset.Shy");
    const auto previousLanguage = toy::kit::gear::GetLanguage();
    toy::kit::gear::SetLanguage(toy::kit::gear::Language::Japanese);
    const auto japanese = LoadLuaTemplate(project, 1);
    toy::kit::gear::SetLanguage(toy::kit::gear::Language::English);
    const auto english = LoadLuaTemplate(project, 1);
    toy::kit::gear::SetLanguage(previousLanguage);
    CHECK(japanese.fields.at("intervalSec").label == "判定間隔");
    CHECK(english.fields.at("intervalSec").label == "Check interval");
    CHECK(japanese.description != english.description);
    CHECK(japanese.draftSource == english.draftSource);
    for (std::size_t i = 0; i < LuaTemplates().size(); ++i)
    {
        const auto& name = LuaTemplates()[i].name;
        const auto reason = PresetLibrary::Unavailable(registry, LoadLuaTemplate(project, i), actor.role);
        CHECK(reason.empty() == (name != "Combat" && name != "ActionSequence"));
    }
    for (const auto* name : {"RushAndMelee", "RangedAndMelee", "AerialFollow",
                             "Dialogue", "AdaptiveMelee", "Idle", "Wander", "Patrol", "ReturnHome", "FollowLeader",
                             "WatchTarget", "Flee", "KeepDistance", "Shy", "Curious",
                             "Timid", "Playful", "Friendly", "Lazy", "Territorial",
                             "AggressiveMelee", "DefensiveMelee", "HitAndRun", "StrafeAndAttack", "MultiMelee", "Caster", "PhasedMelee", "ThreatenAndFlee",
                             "GuardAndCounter", "DodgeAndCounter",
                             "Coward", "Berserker"})
    {
        const auto& spec = specs.at(std::string("ToyKit.Preset.") + name);
        CHECK(spec.preset && !spec.script.empty() && !spec.library.displayName.empty());
        CHECK(!spec.library.category.empty() && !spec.library.tags.empty() && !spec.library.requirements.empty());
    }
    PresetLibrary filter;
    CHECK(filter.Matches("ToyKit.Idle", specs.at("ToyKit.Idle")));
    CHECK(!filter.Matches("Test.Script", LoadLuaTemplate(project, 0)));
    filter.category = "Personality";
    filter.tag = "Animal";
    filter.query = "sHY  恥ずかしがり AdjustDistance";
    CHECK(filter.Matches("ToyKit.Preset.Shy", shy));
    CHECK(!filter.Matches("ToyKit.Preset.Curious", specs.at("ToyKit.Preset.Curious")));
    filter.query = "後ずさり";
    CHECK(filter.Matches("ToyKit.Preset.Shy", shy));
    filter.tag = "Route";
    CHECK(!filter.Matches("ToyKit.Preset.Shy", shy));
    filter.tag.clear();
    filter.category = "Basic";
    CHECK(!filter.Matches("ToyKit.Preset.Shy", shy));
    filter = {"低 HP", "Combat", "Health"};
    CHECK(filter.Matches("ToyKit.Preset.Berserker", specs.at("ToyKit.Preset.Berserker")));
    CHECK(!PresetLibrary::Unavailable(registry, specs.at("ToyKit.Preset.Berserker"), actor.role).empty());
    CHECK(PresetLibrary::Unavailable(registry, specs.at("ToyKit.Preset.Playful"), actor.role).empty());
    CHECK(PresetLibrary::Unavailable(registry, shy, actor.role).empty());
    CHECK(!PresetLibrary::Unavailable(registry, specs.at("ToyKit.Preset.ReturnHome"), actor.role).empty());
    CHECK(!PresetLibrary::Unavailable(registry, specs.at("ToyKit.Preset.FollowLeader"), actor.role).empty());
}

void StateParameterPanel()
{
    using namespace character_designer;
    namespace fs = std::filesystem;
    const Project project{fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"};
    BehaviorIndex index;
    index.Refresh(project.Paths(), project.CurrentEvents());
    auto actor = index.characters.at("Ninja");
    auto graph = index.definitions.at("Ninja");
    auto& follow = graph.states.front();
    follow.parameters = {{"followDistance", 10.9f}, {"stopDistance", 8.9f}, {"returnDistance", 4}, {"maxLeaderDistance", 20}};
    const auto draw = [&] {
        BehaviorDesigner designer;
        designer.Open(graph, index.nativeOnly.contains(graph.id));
        const auto path = fs::temp_directory_path() /
            ("ToyStatePanel-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({880, 670});
        ImGui::Begin("Behavior test");
        ImGui::LogToFile(0, path.string().c_str());
        designer.Draw(project, index, actor, nullptr, [](const auto&, const auto&) {});
        ImGui::LogFinish();
        ImGui::End();
        ImGui::Render();
        std::ifstream file(path);
        std::string log{std::istreambuf_iterator<char>(file), {}};
        file.close();
        fs::remove(path);
        return log;
    };
    using namespace toy::kit::gear;
    const auto language = GetLanguage();
    SetLanguage(Language::Japanese);
    const auto invalid = draw();
    CHECK(invalid.find("保存・再生できません") != std::string::npos);
    CHECK(invalid.find("合流距離を追従開始距離") != std::string::npos);
    follow.parameters["returnDistance"] = 12;
    follow.behavior = "ToyKit.Idle";
    follow.implementation = "C++";
    const auto corrected = draw();
    CHECK(corrected.find("保存・再生できません") == std::string::npos);
    CHECK(corrected.find("状態パラメーター") < corrected.find("10.900"));
    SetLanguage(Language::English);
    const auto english = draw();
    CHECK(english.find("State parameters") < english.find("10.900"));
    CHECK(english.find("10.900") != std::string::npos);
    CHECK(corrected.find("10.900") != std::string::npos && corrected.find("12.000") != std::string::npos);
    actor = index.characters.at("Hisui");
    graph = index.Effective(actor);
    std::swap(graph.states.front(), graph.states.at(1));
    auto& battle = graph.states.front();
    battle.parameters["closeResponse"] = 3;
    battle.parameters["repositionMode"] = 1;
    const auto ranged = draw();
    CHECK(ranged.find("Dodge first") != std::string::npos);
    CHECK(ranged.find("Random side") != std::string::npos);
    battle.behavior = "ToyKit.Preset.DodgeAndCounter";
    battle.parameters = {{"dodgeDirection", 2}};
    CHECK(draw().find("Alternating sides") != std::string::npos);
    actor = index.characters.at("Momotaro");
    graph = index.Effective(actor);
    CHECK(!index.nativeOnly.contains(actor.id));
    const auto editable = draw();
    CHECK(editable.find("Save overrides") == std::string::npos);
    CHECK(editable.find("Add transition") != std::string::npos);
    // C++ 原本を開く場合の編集制限も同じグラフで確認する。
    index.nativeOnly.insert(graph.id);
    const auto locked = draw();
    CHECK(locked.find("Save overrides") != std::string::npos);
    CHECK(locked.find("Add transition") == std::string::npos);
    CHECK(locked.find("TargetLocked") != std::string::npos);
    SetLanguage(Language::Japanese);
    const auto japanese = draw();
    CHECK(japanese.find("差分を保存") != std::string::npos);
    CHECK(japanese.find("遷移を追加") == std::string::npos);
    SetLanguage(language);
}

void BehaviorViews()
{
    using namespace character_designer;
    namespace fs = std::filesystem;
    const Project project{fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"};
    BehaviorIndex index;
    index.Refresh(project.Paths(), project.CurrentEvents());
    auto actor = index.characters.at("SarukichiCompanion");
    BehaviorDesigner designer;
    auto& io = ImGui::GetIO();
    io.ConfigMacOSXBehaviors = false;
    auto frame = [&](const char* next = nullptr) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({880, 660});
        ImGui::Begin("Behavior views");
        designer.Draw(project, index, actor, nullptr, [](const auto&, const auto&) {});
        if (next)
        {
            ImGui::ActivateItemByID(ImGui::GetID(next));
        }
        ImGui::End();
        ImGui::Render();
    };
    auto pane = [](std::string_view name) -> ImGuiWindow* {
        for (auto* window : ImGui::GetCurrentContext()->Windows)
        {
            if (window->Active && std::string_view(window->Name).find(name) != std::string_view::npos)
            {
                return window;
            }
        }
        return nullptr;
    };
    // 検索中は割り当てを維持し、結果を選んだときだけ変更する。
    designer.Open(index.definitions.at("SarukichiCompanion"));
    frame();
    auto* inspector = pane("Behavior settings");
    CHECK(inspector);
    ImGui::ActivateItemByID(inspector->GetID("##Behavior"));
    frame();
    frame();
    auto* results = pane("Preset results");
    CHECK(results && results->ParentWindow);
    auto* popup = results->ParentWindow;
    CHECK(results->ScrollMax.y > 0);
    ImGui::ActivateItemByID(popup->GetID("##Category"));
    frame();
    frame();
    auto* categories = pane("##Combo_01");
    CHECK(categories);
    ImGui::ActivateItemByID(categories->GetID("Personality"));
    frame();
    frame();
    CHECK(results->Active && results->ScrollMax.y == 0 && !designer.Dirty());
    ImGui::ActivateItemByID(popup->GetID("Clear"));
    frame();
    frame();
    CHECK(results->ScrollMax.y > 0);
    ImGui::ActivateItemByID(popup->GetID("##PresetSearch"));
    frame();
    io.AddInputCharactersUTF8("curious");
    frame();
    frame();
    CHECK(!designer.Dirty() && results->ScrollMax.y == 0);
    ImGui::ActivateItemByID(results->GetID("###ToyKit.Preset.Curious"));
    frame();
    frame();
    CHECK(designer.Dirty() && !pane("Preset results"));

    designer.Open(index.definitions.at("SarukichiCompanion"));
    frame();
    auto* states = pane("State list");
    CHECK(states);
    ImGui::ActivateItemByID(states->GetID("Agent"));
    frame();
    auto* settingsPane = pane("Behavior settings");
    CHECK(settingsPane && !settingsPane->DC.ChildWindows.Size);
    ImGui::ActivateItemByID(settingsPane->GetID("Target policy"));
    frame();
    CHECK(!designer.Dirty());
    io.AddKeyEvent(ImGuiKey_Escape, true);
    frame();
    io.AddKeyEvent(ImGuiKey_Escape, false);
    // 作品固有 Lua に依存せず、テスト内で作成した下書きを編集する。
    designer.Open(index.definitions.at("SarukichiCompanion"));
    frame();
    inspector = pane("Behavior settings");
    CHECK(inspector);
    ImGui::ActivateItemByID(inspector->GetID("Lua"));
    frame();
    inspector->StateStorage.SetInt(inspector->GetID("State parameters"), 0);
    inspector->StateStorage.SetInt(inspector->GetID("New Lua Behavior"), 1);
    frame();
    frame();
    ImGui::ActivateItemByID(inspector->GetID("Template"));
    frame();
    frame();
    auto* templates = pane("##Combo_00");
    CHECK(templates);
    ImGui::ActivateItemByID(templates->GetID("Combat"));
    frame();
    frame();
    CHECK(!designer.Dirty());
    ImGui::ActivateItemByID(inspector->GetID("Name"));
    frame();
    io.AddInputCharactersUTF8("TemplateProbe");
    frame();
    ImGui::ActivateItemByID(inspector->GetID("Create and assign to selected state"));
    frame();
    frame();
    CHECK(designer.Dirty() && designer.Edits().scripts.contains("OniTaiji.TemplateProbe"));
    const auto& created = designer.Edits().scripts.at("OniTaiji.TemplateProbe");
    CHECK(created.defaults.at("cooldownSec") == 1 && created.draftSource->find("ToyKit.Melee") != std::string::npos);
    CHECK(!inspector->StateStorage.GetInt(inspector->GetID("New Lua Behavior")));
    inspector->StateStorage.SetInt(inspector->GetID("State parameters"), 1);
    frame();

    frame("Graph");
    CHECK(pane("State list"));
    frame("Code");
    CHECK(pane("Graph rules"));
    frame("API Reference");
    CHECK(!pane("State list") && pane("Behavior settings"));
    frame();
    CHECK(pane("Code reference"));
    auto* settings = pane("Behavior settings");
    CHECK(settings && settings->DC.ChildWindows.Size);
    const auto input = settings->DC.ChildWindows.back()->ChildId;
    ImGui::ActivateItemByID(input);
    frame();
    CHECK(ImGui::GetActiveID() == input);
    io.AddInputCharactersUTF8("x");
    frame();
    const auto& edits = designer.Edits();
    const std::string id{"OniTaiji.TemplateProbe"};
    CHECK(edits.scripts.contains(id));
    const auto draft = edits.scripts.at(id).draftSource;
    io.AddKeyEvent(ImGuiKey_Escape, true);
    frame();
    CHECK(pane("State list") && edits.scripts.at(id).draftSource == draft);
    io.AddKeyEvent(ImGuiKey_Escape, false);
    frame("Code");
    frame();
    ImGui::ActivateItemByID(input);
    frame();
    CHECK(ImGui::GetActiveID() == input);
    frame(); // Register the active editor’s shortcut routing.
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_Z, true);
    frame();
    CHECK(!edits.scripts.contains(id) || edits.scripts.at(id).draftSource != draft);
    io.AddKeyEvent(ImGuiKey_Z, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frame("Back");
    frame();
    CHECK(pane("State list"));
}

void CombatActionEditing()
{
    using namespace character_designer;
    const Project project{std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"};
    auto actor = character::ReadCharacter(project.game / "KitGear/Characters/Orc.json");
    auto draw = [&](const char* activate)
    {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({850, 680});
        ImGui::Begin("Combat actions test");
        ImGui::SetNextItemOpen(true);
        parameters::CombatActions(actor, project.Paths());
        if (activate)
        {
            ImGui::ActivateItemByID(ImGui::GetID(activate));
        }
        ImGui::End();
        ImGui::Render();
    };
    draw("ToyKit.Rush");
    draw("ToyKit.ProjectileAttack");
    draw(nullptr);
    CHECK(actor.FindAction<toy::kit::RushDesc>() && actor.FindAction<toy::kit::ProjectileAttackDesc>());
    CHECK(actor.motions.projectileAttack == actor.motions.attack);
    actor.FindAction<toy::kit::ProjectileAttackDesc>()->projectile = "Feather";
    auto copy = character::ParseCharacter(character::CharacterJson(actor));
    CHECK(copy.actions == actor.actions);
    parameters::ChangeRole(copy, CharacterRole::NPC);
    CHECK(!copy.FindAction<toy::kit::RushDesc>() && !copy.FindAction<toy::kit::ProjectileAttackDesc>());
}

void LuaEditing()
{
    using namespace character_designer;
    toy::kit::gear::LuaSource source;
    const Project project{std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"};
    source.SetDiagnostic(toy::kit::LuaEngine::CheckSyntax(*LoadLuaTemplate(project, 0).draftSource));
    CHECK(source.error.empty());
    source.SetDiagnostic(toy::kit::LuaEngine::CheckSyntax("local x = 1\nlocal = 2"));
    CHECK(source.errorLine == 2);
    std::string text = "local x = 1 --[=[\n日本語]=]\nctx:request('ToyKit.Idle'); error('never run')\n";
    source.SetDiagnostic(toy::kit::LuaEngine::CheckSyntax(text));
    CHECK(source.error.empty());
    source.Highlight(text);
    CHECK(source.lines.size() == 4);
    CHECK(source.lines[1].spans.at(0).kind == toy::kit::gear::LuaSource::Kind::Comment);

    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {900, 700};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    BehaviorLua editor;
    rt::CharacterRegistry api;
    api.actions["ToyKit.Idle"].id = "ToyKit.Idle";
    auto candidates = [&](std::string code, size_t pos) {
        editor.Open(code);
        return editor.Candidates(code,pos,api,CharacterDesc{});
    };
    const auto annotations = BehaviorLuaAnnotations(api);
    auto allMethods = candidates("ctx:",4);
    CHECK(allMethods.size() == rt::BehaviorContextMethods().size());
    for (const auto& candidate : allMethods)
        CHECK(annotations.find("function Context:" + candidate.signature + " end") != std::string::npos);
    CHECK(candidates("ctx:req",7).at(0).insert == "request()");
    CHECK(candidates("myctx:req",9).empty());
    CHECK(candidates("obj.ctx:req",11).empty());
    CHECK(candidates("ctx : req",9).at(0).insert == "request()");
    CHECK(candidates("-- ctx:req",10).empty());
    CHECK(candidates("\"ctx:req\"",8).empty());
    CHECK(candidates("ctx:request(\"T\")",14).at(0).insert == "ToyKit.Idle\"");
    editor.Open(text);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({800, 500});
    ImGui::Begin("Lua test");
    editor.Draw(text, 250, rt::CharacterRegistry{}, CharacterDesc{});
    ImGui::End();
    ImGui::Render();
    const auto visibleColor = [](ImU32 color) {
        for (const auto* list : ImGui::GetDrawData()->CmdLists)
            for (const auto& vertex : list->VtxBuffer)
                if (vertex.col == color) return true;
        return false;
    };
    using Kind = toy::kit::gear::LuaSource::Kind;
    CHECK(visibleColor(lua_editor::LineNumber()));
    for (auto kind : {Kind::Keyword, Kind::Number, Kind::Comment, Kind::String, Kind::Function})
        CHECK(visibleColor(lua_editor::TokenColor(kind, false)));
    CHECK(lua_editor::TokenColor(Kind::Function, true) != lua_editor::TokenColor(Kind::Function, false));
    CHECK(visibleColor(lua_editor::TokenColor(Kind::Function, true)));
    PlayerOverrides();
    PresetSearch();
    StateParameterPanel();
    BehaviorViews();
    CombatActionEditing();
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}

void SkillDefinitions()
{
    using namespace toy::kit::character;
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    auto player = ReadCharacter(game / "KitGear/Characters/Momotaro.json");
    CHECK(player.resources.at("MP").maximum == 100 && player.actions.size() == 3);
    using toy::kit::ColliderLimits;
    auto limits = player;
    auto& sword = limits.combat.value().hitboxes.at(0);
    CHECK(!sword.bone.empty());
    sword.box.scale[0] = ColliderLimits::MinimumScale(true);
    limits.body.scale[0] = ColliderLimits::MinimumScale(false);
    limits.body.scale[1] = ColliderLimits::kMaxScale;
    limits.body.offset[0] = -ColliderLimits::kMaxOffset;
    const auto roundTrips = [&]()
    {
        try
        {
            return ParseCharacter(CharacterJson(limits)) == limits;
        }
        catch (const std::exception&)
        {
            return false;
        }
    };
    CHECK(roundTrips());
    sword.box.scale[0] = .00009f;
    CHECK(!roundTrips());
    sword.box.scale[0] = .0001f;
    limits.body.scale[0] = .009f;
    CHECK(!roundTrips());
    limits.body.scale[0] = 10.01f;
    CHECK(!roundTrips());
    limits.body.scale[0] = 1.f;
    limits.body.offset[0] = 20.01f;
    CHECK(!roundTrips());
    const auto ids = toy::kit::ListProjectileIds(game_entry::ProjectData(game));
    for (const auto& action : player.ActionsOf<toy::kit::SkillDesc>())
        if (action.type != toy::kit::SkillType::Melee)
            CHECK(std::ranges::find(ids, action.projectile) != ids.end());
    const auto temp = std::filesystem::temp_directory_path() / ("ProjectileIds_" + std::to_string(SDL_GetTicksNS()));
    const auto folder = temp / "KitGear/Projectiles";
    CHECK(toy::kit::ListProjectileIds(game_entry::ProjectData(temp)).empty());
    std::filesystem::create_directories(folder / "nested");
    for (auto name : {"Volley.json", "nested/Ice.json", "bad name.json", "Fire.json.bak01", "Fire.json"})
        std::ofstream(folder / name) << "{}";
    const std::vector<std::string> expected{"Fire", "Volley"};
    CHECK(toy::kit::ListProjectileIds(game_entry::ProjectData(temp)) == expected);
    auto menuPlayer = player;
    menuPlayer.sceneSlots.clear();
    menuPlayer.motionSpeeds = {{"run", 1.25f}, {"idle", .625f}};
    menuPlayer.motionTransitions = {{"idle", "run", .125f}, {"run", "idle", .375f}};
    for (auto& binding : menuPlayer.actions)
    {
        auto& action = std::get<toy::kit::SkillDesc>(binding);
        action.icon.clear();
        action.category = toy::kit::SkillCategory::Physical;
        action.usableFromMenu = true;
        action.effects = {{toy::kit::GameplayEffectType::HealHP, 12}, {toy::kit::GameplayEffectType::HealMP, 8}};
    }
    const auto characters = temp / "KitGear/Characters";
    std::filesystem::create_directories(characters);
    SaveCharacter(game_entry::ProjectData(temp), characters, menuPlayer);
    CHECK(ReadCharacter(characters / (menuPlayer.id + ".json")) == menuPlayer);
    std::filesystem::remove_all(temp);
    auto heal = std::get<toy::kit::SkillDesc>(player.actions.at(2));
    heal.id = "Test.HighHeal";
    heal.effects.at(0).amount = 80;
    player.actions.push_back(heal);
    CHECK(ParseCharacter(CharacterJson(player)) == player);
    auto registry = toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), player).registry;
    CHECK(registry.actions.at(heal.id).Ongoing());
    auto alias = player;
    alias.actions.emplace_back(toy::kit::PresetActionDesc{"Test.Pose", "PlayMotion"});
    CHECK(ParseCharacter(CharacterJson(alias)) == alias);
    const auto resolved = toy::kit::runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), alias);
    CHECK(resolved.registry.actions.at("Test.Pose").argument == toy::kit::runtime::ActionArgument::Motion);
    auto rejects = [&](auto change) {
        auto data = nlohmann::json::parse(CharacterJson(player));
        change(data["actionDefinitions"]);
        try { ParseCharacter(data.dump()); }
        catch (const std::exception&) { return true; }
        return false;
    };
    for (const auto* sound : {"Definitions/SE/Skills/Fire.wav", "Assets/SE/Hit.wav", "ToyKit/SE/Hit.wav"})
    {
        auto copy = player;
        std::get<toy::kit::SkillDesc>(copy.actions.front()).cast.path = sound;
        CHECK(ParseCharacter(CharacterJson(copy)) == copy);
    }
    CHECK(rejects([](auto& a) { a[0]["settings"]["cast"]["path"] = "Definitions/SE/../Fire.wav"; }));
    CHECK(rejects([](auto& a) { a[0]["settings"]["hit"]["path"] = "Assets/SE//Hit.wav"; }));
    CHECK(rejects([](auto& a) { a[0]["settings"]["cast"]["path"] = "ToyKit/SE/."; }));
    CHECK(rejects([](auto& a) { a[2]["id"] = "ToyKit.Melee"; }));
    CHECK(rejects([](auto& a) { a[2]["type"] = "Heal"; }));
    CHECK(rejects([](auto& a) { a[3]["id"] = a[2]["id"]; }));
    CHECK(rejects([](auto& a) { a[3]["settings"]["resource"] = "Missing"; }));
    CHECK(rejects([](auto& a) { a[2]["settings"]["amount"] = 30; }));
    CHECK(rejects([](auto& a) { a[2]["settings"]["effects"].clear(); }));
    CHECK(rejects([](auto& a) { a[2]["settings"]["effects"][0]["amount"] = -1; }));
    CHECK(rejects([](auto& a) { a[2]["settings"]["icon"] = "Definitions/Textures/../bad.png"; }));
    CHECK(rejects([](auto& a) { a[1]["settings"]["usableFromMenu"] = true; }));
    CHECK(rejects([](auto& a) { a[3]["settings"]["cost"] = -1; }));
    CHECK(rejects([](auto& a) { a[0]["settings"]["start"] = .8; }));
    CHECK(rejects([](auto& a) { a[1]["settings"]["projectile"] = "../asset"; }));
    CHECK(rejects([](auto& a) { a[1]["settings"]["effect"] = "FireBall"; }));
    CHECK(rejects([](auto& a) { a[2]["settings"].erase("projectile"); a[2]["settings"]["effect"] = "Heal"; }));
    CHECK(rejects([](auto& a) { a[1]["settings"]["damage"] = 1.5; }));
}

void ProjectCharacterRoundTrip()
{
    using namespace toy::kit::character;
    namespace fs = std::filesystem;
    const auto root = fs::path(__FILE__).parent_path().parent_path().parent_path();
    for (const auto& folder : {root / "Game/OniTaiji/KitGear/Characters", root / "ToyKit/Assets/Templates/Characters",
                               root / "tests/fixtures/Designer/Characters"})
    {
        for (const auto& file : fs::directory_iterator(folder))
        {
            if (file.path().extension() != ".json")
            {
                continue;
            }
            const auto c = ReadCharacter(file.path());
            const auto saved = CharacterJson(c);
            CHECK(CharacterJson(ParseCharacter(saved)) == saved);
            auto original = nlohmann::json::parse(std::ifstream(file.path()));
            const auto result = nlohmann::json::parse(saved);
            // Desc の浮動小数点数は float。JSON の倍精度表現との差だけを除く。
            const auto normalizeFloats = [](auto&& self, nlohmann::json& value) -> void {
                if (value.is_number_float()) value = value.get<float>();
                else if (value.is_structured())
                    for (auto& child : value) self(self, child);
            };
            normalizeFloats(normalizeFloats, original);
            CHECK(result == original);
            CHECK(!result.contains("actions"));
        }
    }
}

} // namespace

void RunCharacterDesignerTests()
{
    MarkerEditing();
    CharacterFileFormat();
    NonCombatPlayerParameters();
    RoleEditing();
    PlayerCameraSettings();
    GraphAssignmentRoundTrip();
    LuaEditing();
    SkillDefinitions();
    ProjectCharacterRoundTrip();
}
} // namespace tests
