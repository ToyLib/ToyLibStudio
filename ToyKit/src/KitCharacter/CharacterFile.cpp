#include "KitStudio/StudioPaths.h"
#include "KitCharacter/CharacterFile.h"
#include "KitCharacter/NPCRegistry.h"
#include "Utils/JsonHelper.h"
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <type_traits>
#include <fstream>
#include <stdexcept>

namespace toy::kit::character {
bool ValidMotions(const CharacterData& c, std::size_t clipCount)
{
    for (const auto& binding : MotionBindings)
    {
        if (!c.UsesMotion(binding))
        {
            continue;
        }
        const int index = c.motions.*binding.member;
        if (index < 0 || static_cast<std::size_t>(index) >= clipCount)
        {
            return false;
        }
    }
    if (c.role == CharacterRole::Player)
    {
        for (const auto& binding : PlayerMotionBindings)
        {
            if (static_cast<std::size_t>(c.player.motions.*binding.member) >= clipCount)
            {
                return false;
            }
        }
    }
    return true;
}

bool ValidNPCScript(const std::string& script)
{
    if (!script.starts_with("Scripts/") || !script.ends_with(".lua") ||
        script.find_first_of("\\:") != std::string::npos || script.find('\0') != std::string::npos)
        return false;
    std::string_view path(script);
    while (true)
    {
        const auto end = path.find('/');
        const auto part = path.substr(0, end);
        if (part.empty() || part.front() == '.' || part.back() == ' ' || part.back() == '.') return false;
        if (end == path.npos) return true;
        path.remove_prefix(end + 1);
    }
}

std::filesystem::path NPCScriptPath(const std::filesystem::path& assets, const std::string& script)
{
    namespace fs = std::filesystem;
    if (assets.empty() || !ValidNPCScript(script)) return {};
    auto file = assets;
    for (const auto& component : fs::path(std::u8string(script.begin(), script.end())))
    {
        file /= component;
        std::error_code ec;
        const auto status = fs::symlink_status(file, ec);
        if (fs::is_symlink(status) || (ec && ec != std::errc::no_such_file_or_directory)) return {};
    }
    return file;
}

bool ValidId(const std::string& id)
{
    return StudioPaths::ValidId(id);
}

namespace {
using Json = nlohmann::json;
constexpr int CharacterVersion = 9;
constexpr int MachineVersion = 10;
constexpr int RuntimeVersion = 12;

Json EncodeMachine(const StateMachineData& machine)
{
    Json states = Json::array(), transitions = Json::array();
    for (const auto& state : machine.states)
    {
        Json row{{"id", state.id}, {"behavior", state.behavior}};
        if (!state.script.empty()) row["script"] = state.script;
        if (!state.parameters.empty()) row["parameters"] = state.parameters;
        states.push_back(std::move(row));
    }
    for (const auto& rule : machine.transitions)
    {
        Json row{{"from", rule.from}, {"to", rule.to}, {"condition", rule.condition}};
        if (!rule.args.empty()) row["args"] = rule.args;
        transitions.push_back(std::move(row));
    }
    return {{"initial", machine.initial}, {"states", std::move(states)}, {"transitions", std::move(transitions)}};
}

void CheckKeys(const Json& object, std::initializer_list<std::string_view> keys)
{
    if (!object.is_object()) throw std::runtime_error("Expected state machine object");
    for (auto it = object.begin(); it != object.end(); ++it)
        if (std::find(keys.begin(), keys.end(), it.key()) == keys.end())
            throw std::runtime_error("Unknown state machine field: " + it.key());
}

BehaviorArgs ReadArgs(const Json& row, const char* field)
{
    BehaviorArgs args;
    if (!row.contains(field)) return args;
    const auto& values = row.at(field);
    if (!values.is_object()) throw std::runtime_error("Expected numeric arguments");
    for (const auto& [key, value] : values.items())
    {
        if (!value.is_number() || !std::isfinite(value.get<float>()))
            throw std::runtime_error("Invalid numeric argument: " + key);
        args[key] = value.get<float>();
    }
    return args;
}

StateMachineData DecodeMachine(const Json& object)
{
    CheckKeys(object, {"initial", "states", "transitions"});
    StateMachineData machine;
    object.at("initial").get_to(machine.initial);
    if (!object.at("states").is_array() || !object.at("transitions").is_array())
        throw std::runtime_error("Expected states and transitions arrays");
    for (const auto& row : object.at("states"))
    {
        CheckKeys(row, {"id", "behavior", "script", "parameters"});
        machine.states.push_back({row.at("id").get<std::string>(), row.at("behavior").get<std::string>(),
                                  row.value("script", std::string{}), ReadArgs(row, "parameters")});
    }
    for (const auto& row : object.at("transitions"))
    {
        CheckKeys(row, {"from", "to", "condition", "args"});
        machine.transitions.push_back({row.at("from").get<std::string>(), row.at("to").get<std::string>(),
                                       row.at("condition").get<std::string>(), ReadArgs(row, "args")});
    }
    return machine;
}

Json Box(const Collider& collider)
{
    return {{"offset", collider.offset}, {"scale", collider.scale}};
}

template<class Enum, std::size_t N>
Enum ReadEnum(const Json& object, const char* key, const char* const (&names)[N])
{
    const auto& value = object.at(key);
    for (std::size_t i = 0; i < N; ++i)
    {
        if (value == names[i])
        {
            return static_cast<Enum>(i);
        }
    }
    throw std::runtime_error(std::string("Invalid character field: ") + key);
}

Json Encode(const CharacterData& c)
{
    Json data = {
        {"version", c.behavior.machine ? MachineVersion : CharacterVersion}, {"role", RoleNames[static_cast<int>(c.role)]}, {"id", c.id}, {"name", c.name}, {"model", c.model},
        {"enableGroundPose", c.enableGroundPose},
        {"footstepSound", c.footstepSound}, {"footstepVolume", c.footstepVolume},
        {"scale", c.scale}, {"yaw", c.yaw},
        {"body", Box(c.body)},
        {"vision", {{"fov", c.fov}, {"distance", c.sight},
                    {"nearDistance", c.nearDistance}, {"requireLOS", c.requireLOS}}}
    };
    for (const auto& marker : c.markers)
        data["markers"].push_back({{"id", marker.id}, {"position", marker.position}});
    const auto& look = c.appearance;
    data["appearance"] = {
        {"font", look.font}, {"candidateTexture", look.candidateTexture},
        {"fitToGroundPlane", look.fitToGroundPlane},
        {"lockedTexture", look.lockedTexture}, {"rootBone", look.rootBone},
        {"fontSize", look.fontSize}, {"nameColor", look.nameColor},
        {"showHpOnNameBoard", look.showHpOnNameBoard},
        {"useSceneNameBoard", look.useSceneNameBoard},
        {"nameMaxDistance", look.nameMaxDistance}, {"nameFadeDistance", look.nameFadeDistance},
        {"nameHeight", look.nameHeight}, {"toon", look.toon}, {"contour", look.contour}
    };
    for (const auto& binding : MotionBindings)
    {
        if (c.UsesMotion(binding))
        {
            data["motions"][binding.key] = c.motions.*binding.member;
        }
    }
    if (c.role == CharacterRole::Player)
    {
        auto& player = data["player"];
        player["orbitWallCollision"] = c.player.orbitWallCollision;
        player["followWallCollision"] = c.player.followWallCollision;
        for (const auto& binding : PlayerMotionBindings)
        {
            player["motions"][binding.key] = c.player.motions.*binding.member;
        }
        player["lockOn"] = {{"enabled", c.player.lockOn}, {"breakDistance", c.player.breakDistance},
                            {"lostGraceSec", c.player.lostGraceSec}};
    }
    const auto& b = c.behavior;
    if (b.machine) data["behavior"] = EncodeMachine(*b.machine);
    else
    {
        data["behavior"] = {
            {"routine", RoutineNames[static_cast<int>(b.standard.routine)]},
            {"trigger", TriggerNames[static_cast<int>(b.standard.trigger)]}
        };
        if (b.standard.routine == Routine::Lua)
        {
            data["behavior"]["script"] = b.script;
            if (!b.scriptParameters.empty()) data["behavior"]["parameters"] = b.scriptParameters;
        }
    }
    if (c.role == CharacterRole::Companion)
    {
        const auto& f = c.companion;
        auto& settings = data["companion"];
        settings = {{"maxLeaderDistance", f.maxLeaderDistance}, {"returnDistance", f.returnDistance}};
        // v12 FollowLeader reads its thresholds from the state. Preserve custom legacy trait values.
        if (c.stateGraph.empty() || f.followDistance != CompanionDesc{}.followDistance ||
            f.stopDistance != CompanionDesc{}.stopDistance)
        {
            settings["followDistance"] = f.followDistance;
            settings["stopDistance"] = f.stopDistance;
        }
    }
    if (c.role == CharacterRole::Companion || c.role == CharacterRole::Enemy)
    {
        data["targeting"] = {{"policy", TargetPolicyNames[static_cast<int>(b.targeting.policy)]},
                             {"switchCooldownSec", b.targeting.switchCooldownSec}};
    }
    data["wanderRadius"] = b.wanderRadius;
    if (c.role == CharacterRole::NPC)
    {
        for (const auto& p : ChaseParameters)
        {
            data["chase"][p.key] = b.chase.*p.member;
        }
    }
    for (const auto& p : FleeParameters)
    {
        data["flee"][p.key] = b.flee.*p.member;
    }
    if (c.hasCombat)
    {
        auto& combat = data["combat"];
        combat = {{"hp", c.hp}, {"damage", c.damage}, {"attack", Box(c.attack)}, {"disengage", b.disengageDistance}};
        combat["despawnOnDeath"] = c.despawnOnDeath;
        combat["knockback"] = {{"enabled", c.knockback.enabled}, {"distance", c.knockback.distance},
                               {"duration", c.knockback.duration}};
        combat["approachOnAttack"] = b.personality.approachOnAttack;
        combat["maxApproach"] = b.personality.maxApproach;
        combat["style"] = CombatStyleNames[static_cast<int>(b.GetCombatStyle())];
        for (const auto& p : CombatParameters)
        {
            combat["personality"][p.key] = b.personality.*p.member;
        }
    }
    if (!c.stateGraph.empty())
    {
        data["version"] = RuntimeVersion;
        data["stateGraph"] = c.stateGraph;
        data["actions"] = c.actions;
        for (const auto* key : {"behavior", "chase", "wanderRadius"}) data.erase(key);
        if (std::ranges::find(c.actions, "ToyKit.Flee") == c.actions.end()) data.erase("flee");
    }
    return data;
}

// 数値変換前に範囲と整数型を検証し、壊れた設定を暗黙に丸めない。
template<typename T>
T Number(const Json& value, T low, T high)
{
    if (!value.is_number() || (std::is_integral_v<T> && !value.is_number_integer()))
    {
        throw std::runtime_error("Invalid numeric type.");
    }
    using Checked = std::conditional_t<std::is_integral_v<T>, double, T>;
    const auto number = value.get<Checked>();
    if (!(number >= low && number <= high))
    {
        throw std::runtime_error("Invalid number or out of range.");
    }
    return static_cast<T>(number);
}

Collider ReadBox(const Json& box)
{
    Collider result;
    const auto& offset = box.at("offset");
    const auto& scale = box.at("scale");
    if (!offset.is_array() || !scale.is_array() || offset.size() != 3 || scale.size() != 3)
    {
        throw std::runtime_error("Expected XYZ collider values.");
    }
    for (size_t i = 0; i < 3; ++i)
    {
        result.offset[i] = Number(offset.at(i), -20.f, 20.f);
        result.scale[i] = Number(scale.at(i), .01f, 10.f);
    }
    return result;
}

// アセットルートの外を指すパスは受け付けない。
std::string AssetPath(const Json& value, bool allowEmpty)
{
    const auto text = value.get<std::string>();
    const std::filesystem::path path(text);
    bool outside = path.has_root_path() || (text.empty() && !allowEmpty);
    for (const auto& part : path)
    {
        outside = outside || part == "..";
    }
    if (outside)
    {
        throw std::runtime_error("Invalid asset path: " + text);
    }
    return text;
}

CharacterData Decode(const Json& data)
{
    const auto& version = data.at("version");
    if (!version.is_number_integer() || (version != CharacterVersion && version != MachineVersion && version != RuntimeVersion))
    {
        throw std::runtime_error("Unsupported character version. Expected 9, 10 or 12.");
    }

    CharacterData c;
    c.model = AssetPath(data.at("model"), false);
    if (data.contains("markers"))
    {
        std::unordered_set<std::string> ids;
        for (const auto& entry : data.at("markers").get_ref<const Json::array_t&>())
        {
            CharacterMarker marker;
            marker.id = entry.at("id").get<std::string>();
            if (marker.id.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
                marker.id.find('\0') != std::string::npos || !ids.insert(marker.id).second)
                throw std::runtime_error("Invalid or duplicate character marker ID: " + marker.id);
            const auto& p = entry.at("position");
            if (!p.is_array() || p.size() != 3)
                throw std::runtime_error("Character marker position must be [x,y,z]");
            constexpr float limit = std::numeric_limits<float>::max();
            for (size_t i = 0; i < 3; ++i) marker.position[i] = Number(p.at(i), -limit, limit);
            c.markers.push_back(std::move(marker));
        }
    }
    c.footstepVolume = Number(data.at("footstepVolume"), 0.f, 1.f);
    c.footstepSound = AssetPath(data.at("footstepSound"), true);
    c.role = ReadEnum<CharacterRole>(data, "role", RoleNames);
    c.hasCombat = data.contains("combat");
    data.at("enableGroundPose").get_to(c.enableGroundPose);

    auto& b = c.behavior;
    const auto& behavior = data.at(version == RuntimeVersion ? "stateGraph" : "behavior");
    if (version == RuntimeVersion)
    {
        c.stateGraph = behavior.get<std::string>();
        if (!ValidId(c.stateGraph)) throw std::runtime_error("Invalid behavior ID");
        data.at("actions").get_to(c.actions);
        std::unordered_set<std::string> seen;
        for (const auto& id : c.actions)
            if (id.empty() || !seen.insert(id).second) throw std::runtime_error("Invalid or duplicate action " + id);
    }
    else if (version == MachineVersion)
    {
        b.machine = DecodeMachine(behavior);
        ValidateStateMachine(c);
    }
    else
    {
        if (behavior.contains("states") || behavior.contains("transitions") || behavior.contains("initial"))
            throw std::runtime_error("State machines require character version 10.");
        b.standard.routine = ReadEnum<Routine>(behavior, "routine", RoutineNames);
        b.standard.trigger = ReadEnum<CombatTrigger>(behavior, "trigger", TriggerNames);
        if (b.standard.routine == Routine::Lua)
        {
            if (c.role != CharacterRole::NPC) throw std::runtime_error("Lua routine requires NPC role.");
            b.scriptParameters = ReadArgs(behavior, "parameters");
            b.script = behavior.value("script", std::string{});
            if (!ValidNPCScript(b.script)) throw std::runtime_error("Select a Lua script under Assets/Scripts.");
        }
        if (c.role != CharacterRole::NPC && b.standard.routine == Routine::Chase)
        {
            throw std::runtime_error("Chase routine requires NPC role.");
        }
    }
    if (c.role == CharacterRole::Companion)
    {
        if (!c.hasCombat || (c.stateGraph.empty() && !b.machine && (b.standard.routine != Routine::Idle || b.standard.trigger != CombatTrigger::OnSight)))
        {
            throw std::runtime_error("Companion requires combat, Idle and OnSight.");
        }
        const auto& f = data.at("companion");
        const bool hasFollow = c.stateGraph.empty() || f.contains("followDistance") || f.contains("stopDistance");
        if (hasFollow)
        {
            c.companion.followDistance = Number(f.at("followDistance"), 0.f, 100.f);
            c.companion.stopDistance = Number(f.at("stopDistance"), 0.f, 100.f);
        }
        c.companion.maxLeaderDistance = Number(f.at("maxLeaderDistance"), 0.f, 100.f);
        c.companion.returnDistance = Number(f.at("returnDistance"), 0.f, 100.f);
        if (hasFollow ? !c.companion.IsValid() : !c.companion.ValidRegroup())
        {
            throw std::runtime_error("Invalid companion distances.");
        }
    }
    if (c.role == CharacterRole::Companion || c.role == CharacterRole::Enemy)
    {
        const auto& t = data.at("targeting");
        b.targeting.policy = ReadEnum<TargetPolicy>(t, "policy", TargetPolicyNames);
        b.targeting.switchCooldownSec = Number(t.at("switchCooldownSec"), 0.f, 10.f);
    }
    data.at("id").get_to(c.id);
    data.at("name").get_to(c.name);
    if (!ValidId(c.id) || c.name.find('\0') != std::string::npos)
    {
        throw std::runtime_error("Invalid character ID or name.");
    }
    c.scale = Number(data.at("scale"), .1f, 6.f);
    c.yaw = Number(data.at("yaw"), -180.f, 180.f);
    c.body = ReadBox(data.at("body"));
    const auto& vision = data.at("vision");
    c.fov = Number(vision.at("fov"), 1.f, 180.f);
    c.sight = Number(vision.at("distance"), 1.f, 50.f);
    c.nearDistance = Number(vision.at("nearDistance"), 0.f, 50.f);
    vision.at("requireLOS").get_to(c.requireLOS);

    const auto& source = data.at("appearance");
    auto& look = c.appearance;
    look.font = AssetPath(source.at("font"), true);
    look.candidateTexture = AssetPath(source.at("candidateTexture"), true);
    source.at("fitToGroundPlane").get_to(look.fitToGroundPlane);
    look.lockedTexture = AssetPath(source.at("lockedTexture"), true);
    source.at("rootBone").get_to(look.rootBone);
    look.fontSize = Number(source.at("fontSize"), 1, 256);
    const auto& rgb = source.at("nameColor");
    if (!rgb.is_array() || rgb.size() != 3)
    {
        throw std::runtime_error("Expected RGB nameColor.");
    }
    for (size_t i = 0; i < 3; ++i)
    {
        look.nameColor[i] = Number(rgb.at(i), 0.f, 1.f);
    }
    source.at("showHpOnNameBoard").get_to(look.showHpOnNameBoard);
    look.nameHeight = Number(source.at("nameHeight"), -5.f, 30.f);
    source.at("useSceneNameBoard").get_to(look.useSceneNameBoard);
    look.nameMaxDistance = Number(source.at("nameMaxDistance"), 0.f, 1000.f);
    look.nameFadeDistance = Number(source.at("nameFadeDistance"), 0.f, 1000.f);
    source.at("toon").get_to(look.toon);
    look.contour = Number(source.at("contour"), .9f, 1.2f);

    if (version != RuntimeVersion)
    {
        b.wanderRadius = Number(data.at("wanderRadius"), .01f, 25.f);
        if (c.role == CharacterRole::NPC)
        {
            for (const auto& p : ChaseParameters)
            {
                b.chase.*p.member = Number(data.at("chase").at(p.key), p.min, p.max);
            }
        }
    }
    if (version != RuntimeVersion || data.contains("flee"))
    {
        const auto& flee = data.at("flee");
        for (const auto& p : FleeParameters)
        {
            b.flee.*p.member = Number(flee.at(p.key), p.min, p.max);
        }
        if (b.flee.fleeDurationMin > b.flee.fleeDurationMax ||
            b.flee.observeDurationMin > b.flee.observeDurationMax)
        {
            throw std::runtime_error("Invalid duration range.");
        }

    }
    if (c.hasCombat)
    {
        const auto& combat = data.at("combat");
        c.hp = Number(combat.at("hp"), 1, 500);
        c.damage = Number(combat.at("damage"), 1, 100);
        c.attack = ReadBox(combat.at("attack"));
        combat.at("despawnOnDeath").get_to(c.despawnOnDeath);
        const auto& kb = combat.at("knockback");
        kb.at("enabled").get_to(c.knockback.enabled);
        c.knockback.distance = Number(kb.at("distance"), 0.f, 20.f);
        c.knockback.duration = Number(kb.at("duration"), 0.01f, 5.f);
        combat.at("approachOnAttack").get_to(b.personality.approachOnAttack);
        b.personality.maxApproach = Number(combat.at("maxApproach"), 0.f, 20.f);
        b.disengageDistance = Number(combat.at("disengage"), 1.f, 100.f);
        const auto style = ReadEnum<CombatStyle>(combat, "style", CombatStyleNames);
        // プリセットでは個体固有の値だけ指定してもよい。
        if (style == CombatStyle::Custom || combat.contains("personality"))
        {
            const auto& values = combat.at("personality");
            if (!values.is_object())
            {
                throw std::runtime_error("Invalid combat.personality");
            }
            for (const auto& p : CombatParameters)
            {
                if (style != CombatStyle::Custom && !values.contains(p.key))
                {
                    continue;
                }
                b.personality.*p.member = Number(values.at(p.key), p.min, p.max);
            }
        }
        b.SetCombatStyle(style);
    }

    const auto& motions = data.at("motions");
    for (const auto& binding : MotionBindings)
    {
        if (c.UsesMotion(binding))
        {
            c.motions.*binding.member = Number(motions.at(binding.key), 0, std::numeric_limits<int>::max());
        }
    }
    if (c.role == CharacterRole::Player)
    {
        const auto& player = data.at("player");
        c.player.orbitWallCollision = player.value("orbitWallCollision", c.player.orbitWallCollision);
        c.player.followWallCollision = player.value("followWallCollision", c.player.followWallCollision);
        const auto& playerMotions = player.at("motions");
        for (const auto& binding : PlayerMotionBindings)
        {
            c.player.motions.*binding.member = Number(playerMotions.at(binding.key), 0, std::numeric_limits<int>::max());
        }
        const auto& lock = player.at("lockOn");
        lock.at("enabled").get_to(c.player.lockOn);
        c.player.breakDistance = Number(lock.at("breakDistance"), 1.f, 100.f);
        c.player.lostGraceSec = Number(lock.at("lostGraceSec"), 0.f, 5.f);
    }
    else
    {
        // Designer で Player に Role を切り替える場合に備え、読み込み済みの有効なクリップで補う。
        const auto& m = c.motions;
        c.player.motions = {m.idle, m.flee, m.idle, m.flee, m.idle, m.idle, m.idle};
        if (c.hasCombat)
        {
            c.player.motions = {m.idle, m.chase, m.idle, m.strafe, m.attack, m.hitReact, m.death};
        }
    }
    return c;
}
} // namespace

std::string CharacterJson(const CharacterData& character)
{
    return Encode(character).dump(2) + "\n";
}

CharacterData ParseCharacter(const std::string& json)
{
    return Decode(Json::parse(json));
}

CharacterData ReadCharacter(const std::filesystem::path& file)
{
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("Cannot open character file.");
    }
    return Decode(Json::parse(input));
}

//=============================================================================
// キャラクター定義の保存
//  書き出した JSON を読み込み時と同じ規則で検証してからファイルを開く。
//  既存ファイルはバックアップを取って置き換え、新規作成時は同名ファイルの上書きを防ぐ。
//=============================================================================
void SaveCharacter(const std::filesystem::path& directory, const CharacterData& c, bool overwrite,
                   const std::filesystem::path& assets)
{
    if (c.behavior.machine)
    {
        const auto root = assets.empty() ? directory.parent_path().parent_path() / "Assets" : assets;
        ValidateCharacterStates(c, root, CharacterStateRegistry::ForAssets(root, c.role));
    }
    const auto data = Encode(c);
    Decode(data);
    std::filesystem::create_directories(directory);
    const auto file = directory / (c.id + ".json");
    if (std::filesystem::exists(file))
    {
        if (!overwrite || !JsonHelper::ReplaceWithBackup(file, data))
        {
            throw std::runtime_error("Could not back up and replace character file.");
        }
        return;
    }
    const auto text = data.dump(2) + "\n";
#ifdef _WIN32
    auto* out = _wfopen(file.c_str(), L"wbx");
#else
    auto* out = std::fopen(file.c_str(), "wbx");
#endif
    if (!out)
    {
        throw std::runtime_error("Cannot create character file.");
    }
    const bool written = std::fwrite(text.data(), 1, text.size(), out) == text.size();
    if (std::fclose(out) != 0 || !written)
    {
        std::filesystem::remove(file);
        throw std::runtime_error("Failed to write character file.");
    }
}
} // namespace toy::kit::character
