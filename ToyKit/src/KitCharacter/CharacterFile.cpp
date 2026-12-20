#include "CharacterValidation.h"
#include "KitStudio/StudioPaths.h"
#include "KitCharacter/CharacterFile.h"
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
bool ValidMotions(const CharacterDesc& c, std::size_t clipCount)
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
        const auto resolved = c.ResolvePlayerMotions();
        for (const auto& binding : PlayerMotionBindings)
        {
            if (static_cast<std::size_t>(resolved.*binding.member) >= clipCount)
            {
                return false;
            }
        }
    }
    return true;
}

std::filesystem::path BehaviorScriptPath(const std::filesystem::path& game, const std::string& script)
{
    namespace fs = std::filesystem;
    if (game.empty() || !ValidBehaviorScriptName(script))
    {
        return {};
    }
    auto file = game;
    const fs::path directory = script.starts_with(GameBehaviorPrefix) ? "Scripts" : BehaviorDirectory;
    const auto relative = directory / fs::path(std::u8string(script.begin(), script.end()));
    for (const auto& component : relative)
    {
        file /= component;
        std::error_code ec;
        const auto status = fs::symlink_status(file, ec);
        if (fs::is_symlink(status) || (ec && ec != std::errc::no_such_file_or_directory))
        {
            return {};
        }
    }
    return file;
}

bool ValidId(const std::string& id)
{
    return StudioPaths::ValidId(id);
}

namespace {
using Json = nlohmann::json;
constexpr int RuntimeVersion = 13;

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

void WriteParameters(Json& data, const char* key, const IntParameters& parameters)
{
    if (!parameters.values.empty())
    {
        data[key] = parameters.values;
    }
}

Json Encode(const CharacterDesc& c)
{
    detail::ValidateCharacterBody(c);
    Json data = {
        {"version", RuntimeVersion}, {"role", RoleNames[static_cast<int>(c.role)]}, {"id", c.id}, {"name", c.name}, {"model", c.model},
        {"enableGroundPose", c.enableGroundPose},
        {"footstepSound", c.footstepSound}, {"footstepVolume", c.footstepVolume},
        {"scale", c.scale}, {"yaw", c.yaw},
        {"body", Box(c.body)},
        {"vision", {{"fov", c.vision.fov}, {"distance", c.vision.distance},
                    {"nearDistance", c.vision.nearDistance}, {"requireLOS", c.vision.requireLOS}}}
    };
    if (!c.stateGraph.empty())
    {
        data["stateGraph"] = c.stateGraph;
    }
    for (const auto& marker : c.markers)
    {
        data["markers"].push_back({{"id", marker.id}, {"position", marker.position}});
    }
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
    if (c.player)
    {
        const auto& control = *c.player;
        auto& player = data["player"];
        player["orbitWallCollision"] = control.orbitWallCollision;
        player["followWallCollision"] = control.followWallCollision;
        for (const auto& binding : PlayerMotionBindings)
        {
            if (const auto clip = control.motions.*binding.setting)
            {
                player["motions"][binding.key] = *clip;
            }
        }
        const PlayerControlDesc defaults;
        if (control.lockOn.has_value() || control.breakDistance != defaults.breakDistance ||
            control.lostGraceSec != defaults.lostGraceSec)
        {
            auto& lock = player["lockOn"];
            lock = {{"breakDistance", control.breakDistance}, {"lostGraceSec", control.lostGraceSec}};
            if (control.lockOn.has_value())
            {
                lock["enabled"] = *control.lockOn;
            }
        }
    }
    WriteParameters(data, "parameters", c.parameters);
    if (c.combat)
    {
        auto& combat = data["combat"];
        combat = {{"attack", Box(c.combat->attack)}};
        WriteParameters(combat, "hitParameters", c.combat->hitParameters);
        combat["knockback"] = {{"enabled", c.combat->knockback.enabled}, {"distance", c.combat->knockback.distance},
                               {"duration", c.combat->knockback.duration}};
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

IntParameters ReadParameters(const Json& data, const char* key)
{
    IntParameters result;
    if (data.contains(key))
    {
        for (const auto& [name, value] : data.at(key).get_ref<const Json::object_t&>())
        {
            result.SetInt(name, Number(value, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
        }
    }
    return result;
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
        result.offset[i] = offset.at(i).get<float>();
        result.scale[i] = scale.at(i).get<float>();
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

// キャラクター定義を内部表現に変換し、役割や戦闘設定に応じて必要なモーションを検証する。
CharacterDesc Decode(const Json& data)
{
    const auto& version = data.at("version");
    if (!version.is_number_integer() || version != RuntimeVersion)
    {
        throw std::runtime_error("Unsupported character version. Expected 13.");
    }

    // 旧フィールドや配置先の誤りを読み飛ばすと、Designer の再保存時に値を失う。
    for (const auto* key : {"hp", "maxHp", "despawnOnDeath", "damage", "attackDamage", "hitParameters"})
    {
        if (data.contains(key))
        {
            throw std::runtime_error(std::string("Invalid character field: ") + key +
                                     ". Use parameters or combat.hitParameters.");
        }
    }
    CharacterDesc c;
    c.parameters = ReadParameters(data, "parameters");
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
            {
                throw std::runtime_error("Invalid or duplicate character marker ID: " + marker.id);
            }
            const auto& p = entry.at("position");
            if (!p.is_array() || p.size() != 3)
            {
                throw std::runtime_error("Character marker position must be [x,y,z]");
            }
            constexpr float limit = std::numeric_limits<float>::max();
            for (size_t i = 0; i < 3; ++i)
            {
                marker.position[i] = Number(p.at(i), -limit, limit);
            }
            c.markers.push_back(std::move(marker));
        }
    }
    c.footstepVolume = Number(data.at("footstepVolume"), 0.f, 1.f);
    c.footstepSound = AssetPath(data.at("footstepSound"), true);
    c.role = ReadEnum<CharacterRole>(data, "role", RoleNames);
    data.at("enableGroundPose").get_to(c.enableGroundPose);

    if (data.contains("stateGraph"))
    {
        c.stateGraph = data.at("stateGraph").get<std::string>();
        if (!ValidId(c.stateGraph))
        {
            throw std::runtime_error("Invalid state graph ID");
        }
    }
    if (data.contains("targeting") || data.contains("flee"))
    {
        throw std::runtime_error("Move targeting and flee settings to StateGraph");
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
    c.vision.fov = Number(vision.at("fov"), 1.f, 180.f);
    c.vision.distance = Number(vision.at("distance"), 1.f, 50.f);
    c.vision.nearDistance = Number(vision.at("nearDistance"), 0.f, 50.f);
    vision.at("requireLOS").get_to(c.vision.requireLOS);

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

    if (data.contains("combat"))
    {
        c.combat.emplace();
        const auto& combat = data.at("combat");
        for (const auto& [key, value] : combat.get_ref<const Json::object_t&>())
        {
            if (key != "attack" && key != "hitParameters" && key != "knockback")
            {
                throw std::runtime_error("Invalid combat field: " + key +
                                         ". Expected attack, hitParameters or knockback.");
            }
        }
        c.combat->hitParameters = ReadParameters(combat, "hitParameters");
        if (combat.contains("attack"))
        {
            c.combat->attack = ReadBox(combat.at("attack"));
        }
        if (combat.contains("knockback"))
        {
            const auto& kb = combat.at("knockback");
            auto& target = c.combat->knockback;
            kb.at("enabled").get_to(target.enabled);
            target.distance = kb.at("distance").get<float>();
            target.duration = kb.at("duration").get<float>();
        }
    }

    if (data.contains("player"))
    {
        const auto& player = data.at("player");
        auto& control = c.player.emplace();
        control.orbitWallCollision = player.value("orbitWallCollision", control.orbitWallCollision);
        control.followWallCollision = player.value("followWallCollision", control.followWallCollision);
        if (player.contains("motions"))
        {
            const auto& clips = player.at("motions");
            for (const auto& [key, value] : clips.get_ref<const Json::object_t&>())
            {
                const auto binding = std::ranges::find(PlayerMotionBindings, key, &PlayerMotionBinding::key);
                if (binding == std::end(PlayerMotionBindings))
                {
                    throw std::runtime_error("Unknown player motion: " + key);
                }
                control.motions.*binding->setting = Number(value, 0, std::numeric_limits<int>::max());
            }
        }
        if (player.contains("lockOn"))
        {
            const auto& lock = player.at("lockOn");
            if (lock.contains("enabled"))
            {
                control.lockOn = lock.at("enabled").get<bool>();
            }
            control.breakDistance = lock.value("breakDistance", control.breakDistance);
            control.lostGraceSec = lock.value("lostGraceSec", control.lostGraceSec);
        }
    }
    detail::ValidateCharacterBody(c);
    const auto& motions = data.at("motions");
    for (const auto& binding : MotionBindings)
    {
        if (c.UsesMotion(binding))
        {
            c.motions.*binding.member = Number(motions.at(binding.key), 0, std::numeric_limits<int>::max());
        }
    }
    return c;
}
} // namespace

std::string CharacterJson(const CharacterDesc& character)
{
    return Encode(character).dump(2) + "\n";
}

CharacterDesc ParseCharacter(const std::string& json)
{
    return Decode(Json::parse(json));
}

CharacterDesc ReadCharacter(const std::filesystem::path& file)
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
void SaveCharacter(const std::filesystem::path& directory, const CharacterDesc& c, bool overwrite)
{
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
