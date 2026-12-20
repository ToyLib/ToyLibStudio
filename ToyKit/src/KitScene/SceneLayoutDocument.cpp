#include "Utils/Log.h"
#include "KitStudio/StudioPaths.h"
#include "KitScene/SceneLayoutDocument.h"
#include "Utils/JsonHelper.h"

#include <algorithm>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <unordered_set>

namespace toy::kit {
namespace {

using Json = nlohmann::json;

float ReadNonNegative(const Json& obj, const char* key)
{
    const auto& value = obj.at(key);
    if (!value.is_number() || !std::isfinite(value.get<float>()) || value.get<float>() < 0)
    {
        throw std::invalid_argument(std::string(key) + " must be a finite non-negative number");
    }
    return value.get<float>();
}

SceneEffectStage ReadStage(const Json& value)
{
    SceneEffectStage stage;
    const auto name = value.at("type").get<std::string>();
    const auto it = std::find(std::begin(PostEffectNames), std::end(PostEffectNames), name);
    if (it == std::end(PostEffectNames))
    {
        throw std::invalid_argument("unknown postEffect type");
    }
    stage.effect.type = static_cast<PostEffectType>(it - std::begin(PostEffectNames));
    auto strength = [](const Json& obj, const char* key) {
        const float f = ReadNonNegative(obj, key);
        if (f > 1)
        {
            throw std::invalid_argument("postEffect intensity exceeds 1");
        }
        return f;
    };
    if (value.contains("animation"))
    {
        if (value.contains("intensity"))
        {
            throw std::invalid_argument("choose animation or intensity");
        }
        const auto& a = value.at("animation");
        stage.animate = true;
        stage.start = strength(a, "start");
        stage.end = strength(a, "end");
        stage.duration = ReadNonNegative(a, "duration");
        if (stage.duration == 0)
        {
            throw std::invalid_argument("postEffect duration must be positive");
        }
        stage.loop = a.value("loop", false);
        stage.pingPong = a.value("pingPong", false);
    }
    else
    {
        stage.effect.intensity = strength(value, "intensity");
    }
    return stage;
}

Vector3 ReadVector(const Json& obj, const char* key)
{
    const auto& values = obj.at(key);
    if (!values.is_array() || values.size() != 3)
    {
        throw std::invalid_argument(std::string(key) + " must be [x, y, z]");
    }
    for (const auto& v : values)
    {
        if (!v.is_number() || !std::isfinite(v.get<float>()))
        {
            throw std::invalid_argument(std::string(key) + " must contain finite numbers");
        }
    }
    return Vector3(values[0].get<float>(), values[1].get<float>(), values[2].get<float>());
}

// 地面の定義から形状と描画設定を読み、指定された種類で利用できる項目を検証する。
GroundDesc ReadGround(const Json& obj)
{
    GroundDesc ground;
    if (obj.contains("terrain") && (obj.contains("model") || obj.contains("planeSize")))
    {
        throw std::invalid_argument("terrain cannot be combined with model or planeSize");
    }
    if (obj.contains("planeSize"))
    {
        if (obj.contains("model") || obj.contains("rotation") || obj.contains("scale"))
        {
            throw std::invalid_argument("planeSize cannot be combined with model, rotation or scale");
        }
        ground.ocean = obj.value("ocean", false);
        auto& sea = ground.oceanSettings;
        if (obj.contains("shallowColor"))
        {
            sea.shallowColor = ReadVector(obj, "shallowColor");
        }
        if (obj.contains("waveStrength"))
        {
            sea.waveStrength = ReadNonNegative(obj, "waveStrength");
        }
        if (obj.contains("waveSpeed"))
        {
            sea.waveSpeed = ReadNonNegative(obj, "waveSpeed");
        }
        if (obj.contains("waveScale"))
        {
            sea.waveScale = ReadNonNegative(obj, "waveScale");
        }
        if (sea.waveScale == 0.f)
        {
            throw std::invalid_argument("waveScale must be positive");
        }
        if (obj.contains("windAngle"))
        {
            const auto& angle = obj.at("windAngle");
            if (!angle.is_number() || !std::isfinite(angle.get<float>()))
            {
                throw std::invalid_argument("windAngle must be a finite angle in degrees");
            }
            sea.windAngle = angle.get<float>();
        }
        if (obj.contains("reflectionStrength"))
        {
            sea.reflectionStrength = ReadNonNegative(obj, "reflectionStrength");
        }
        if (sea.reflectionStrength > 1.f)
        {
            throw std::invalid_argument("reflectionStrength must be between 0 and 1");
        }
        if (obj.contains("sunGlitterStrength"))
        {
            sea.sunGlitterStrength = ReadNonNegative(obj, "sunGlitterStrength");
        }
        auto& shore = sea.shore;
        shore.depthColor = obj.value("depthColor", false);
        shore.foamEnabled = obj.value("foamEnabled", false);
        if (obj.contains("depthRange"))
        {
            shore.depthRange = ReadNonNegative(obj, "depthRange");
        }
        if (obj.contains("foamWidth"))
        {
            shore.foamWidth = ReadNonNegative(obj, "foamWidth");
        }
        if (obj.contains("foamSpeed"))
        {
            shore.foamSpeed = ReadNonNegative(obj, "foamSpeed");
        }
        if (obj.contains("foamStrength"))
        {
            shore.foamStrength = ReadNonNegative(obj, "foamStrength");
        }
        if (obj.contains("foamColor"))
        {
            shore.foamColor = ReadVector(obj, "foamColor");
        }
        if (shore.depthRange <= 0 || shore.foamWidth <= 0)
        {
            throw std::invalid_argument("depthRange and foamWidth must be positive");
        }
        if (shore.foamStrength > 1.f)
        {
            throw std::invalid_argument("foamStrength must be between 0 and 1");
        }
        if (ground.ocean)
        {
            ground.planeColor = Vector3(.015f, .12f, .26f);
        }
        ground.planeSize = ReadNonNegative(obj, "planeSize");
        if (*ground.planeSize <= 0)
        {
            throw std::invalid_argument("planeSize must be positive");
        }
        if (obj.contains("color"))
        {
            ground.planeColor = ReadVector(obj, "color");
        }
    }
    else
    {
        if (obj.contains("ocean"))
        {
            throw std::invalid_argument("ocean requires planeSize");
        }
        const bool generated = obj.contains("terrain");
        auto& file = generated ? ground.terrain : ground.model;
        file = obj.at(generated ? "terrain" : "model").get<std::string>();
        if (generated && !file.ends_with(".terrain.json"))
        {
            throw std::invalid_argument("expected .terrain.json");
        }
        const std::filesystem::path path(file);
        if (path.empty() || path.has_root_path() || !path.has_filename() ||
            file.find_first_of("\\:") != std::string::npos ||
            file.find('\0') != std::string::npos ||
            std::find(path.begin(), path.end(), "..") != path.end())
        {
            throw std::invalid_argument("expected a relative mesh path within the asset mount");
        }
    }
    if (obj.contains("position"))
    {
        ground.position = ReadVector(obj, "position");
    }
    if (obj.contains("rotation"))
    {
        ground.rotation = Quaternion::FromEulerDegrees(ReadVector(obj, "rotation"));
    }
    if (obj.contains("scale"))
    {
        ground.axisScale = ReadVector(obj, "scale");
    }
    if (ground.axisScale.x <= 0 || ground.axisScale.y <= 0 || ground.axisScale.z <= 0)
    {
        throw std::invalid_argument("scale must be positive");
    }
    ground.collision = obj.value("collision", !ground.ocean);
    const auto area = obj.value("playArea", ground.ocean ? "None" : "Auto");
    if (area != "Auto" && area != "None")
    {
        throw std::invalid_argument("expected Auto or None");
    }
    ground.autoPlayArea = area == "Auto";
    return ground;
}

SpawnPointDesc ReadPoint(const Json& obj)
{
    SpawnPointDesc point;
    point.position = ReadVector(obj, "position");
    point.onTop = obj.at("onTop").get<bool>();
    if (obj.contains("maxAlive"))
    {
        const auto& count = obj.at("maxAlive");
        if (!count.is_number_unsigned() || count == 0)
        {
            throw std::invalid_argument("maxAlive must be a positive integer");
        }
        point.maxAlive = count.get<size_t>();
    }
    if (obj.contains("radius"))
    {
        point.radius = ReadNonNegative(obj, "radius");
    }
    if (obj.contains("respawnDelaySec"))
    {
        point.respawnDelaySec = ReadNonNegative(obj, "respawnDelaySec");
    }
    return point;
}

std::vector<SpawnerDesc> ReadSpawners(const Json& root, std::string& location)
{
    std::vector<SpawnerDesc> result;
    location = "spawners";
    const auto& spawners = root.at("spawners");
    if (!spawners.is_array())
    {
        throw std::invalid_argument("expected array");
    }
    for (const auto& entry : spawners)
    {
        location = "spawners[" + std::to_string(result.size()) + "]";
        SpawnerDesc desc;
        desc.type = entry.at("type").get<std::string>();
        if (desc.type.empty())
        {
            throw std::invalid_argument("empty type");
        }
        desc.respawnDelaySec = ReadNonNegative(entry, "respawnDelaySec");

        const auto& points = entry.at("points");
        if (!points.is_array())
        {
            throw std::invalid_argument("points must be an array");
        }
        const auto prefix = location + ".points[";
        for (const auto& point : points)
        {
            location = prefix + std::to_string(desc.points.size()) + "]";
            desc.points.push_back(ReadPoint(point));
        }
        result.push_back(std::move(desc));
    }
    return result;
}

ScenePlacement ReadPlacement(const Json& obj, bool typed)
{
    ScenePlacement item;
    if (typed)
    {
        item.type = obj.at("type").get<std::string>();
        if (item.type.empty())
        {
            throw std::invalid_argument("empty type");
        }
    }
    item.position = ReadVector(obj, "position");
    item.onTop = obj.value("onTop", false);
    if (obj.contains("yaw"))
    {
        const auto& yaw = obj.at("yaw");
        if (!yaw.is_number() || !std::isfinite(yaw.get<float>()))
        {
            throw std::invalid_argument("yaw must be a finite number");
        }
        item.rotation = Quaternion(Vector3::UnitY, Math::ToRadians(yaw.get<float>()));
    }
    if (obj.contains("scale"))
    {
        item.scale = ReadNonNegative(obj, "scale");
        if (*item.scale == 0)
        {
            throw std::invalid_argument("scale must be positive");
        }
    }
    return item;
}

std::vector<ScenePlacement> ReadPlacements(const Json& root, const char* key, std::string& location)
{
    std::vector<ScenePlacement> result;
    if (!root.contains(key))
    {
        return result;
    }
    location = key;
    const auto& entries = root.at(key);
    if (!entries.is_array())
    {
        throw std::invalid_argument("expected array");
    }
    for (size_t i = 0; i < entries.size(); ++i)
    {
        location = std::string(key) + "[" + std::to_string(i) + "]";
        const auto& entry = entries[i];
        auto item = ReadPlacement(entry, true);
        if (std::string_view(key) == "npcs" && entry.contains("patrolGroup"))
        {
            item.patrolGroup = entry.at("patrolGroup").get<std::string>();
            if (item.patrolGroup.empty())
            {
                throw std::invalid_argument("empty patrolGroup");
            }
            if (entry.contains("patrolSpeed"))
            {
                item.patrolSpeed = ReadNonNegative(entry, "patrolSpeed");
            }
            if (item.patrolSpeed == 0)
            {
                throw std::invalid_argument("patrolSpeed must be positive");
            }
        }
        if (entry.contains("targetId"))
        {
            item.targetId = entry.at("targetId").get<std::string>();
            if (!StudioPaths::ValidId(item.targetId) || item.targetId == "Player" ||
                item.type.starts_with("Capture/") || std::string_view(key) == "particles")
            {
                throw std::invalid_argument("Invalid targetId");
            }
        }
        if (std::string_view(key) == "staticObjects" && item.type.starts_with("Capture/"))
        {
            item.captureTarget = entry.value("captureTarget", "Player");
            if (entry.contains("worldSurface"))
            {
                item.worldSurface = entry.at("worldSurface").get<bool>();
            }
        }
        if (std::string_view(key) == "staticObjects" && entry.contains("captureId"))
        {
            item.captureId = entry.at("captureId").get<std::string>();
            if (!item.type.starts_with("Capture/") || !StudioPaths::ValidId(item.captureId))
            {
                throw std::invalid_argument("Invalid captureId");
            }
            if (std::any_of(result.begin(), result.end(), [&](const auto& p) { return p.captureId == item.captureId; }))
            {
                throw std::invalid_argument("Duplicate captureId: " + item.captureId);
            }
        }
        if (entry.contains("repeat"))
        {
            throw std::invalid_argument("repeat is unsupported; use individual placements");
        }
        result.push_back(std::move(item));
    }
    return result;
}

} // namespace

const SceneMarker* MarkerView::Find(std::string_view id) const
{
    for (const auto& marker : mMarkers)
    {
        if (marker.id == id)
        {
            return &marker;
        }
    }
    return nullptr;
}

const SceneMarker* MarkerView::Destination(const SceneMarker& start) const
{
    if (!start.route || start.route->to.empty() || start.route->to == start.id)
    {
        return nullptr;
    }
    return Find(start.route->to);
}

std::vector<ResolvedMarkerRoute> MarkerView::Routes(const std::string& group) const
{
    std::vector<ResolvedMarkerRoute> routes;
    for (const auto& start : Group(group))
    {
        if (const auto* end = Destination(start))
        {
            routes.push_back({start.position, end->position, start.route->period, start.route->phase});
        }
    }
    return routes;
}

// エラー時にファイル名と該当箇所を報告できるように location を記録する。
static std::optional<SceneLayoutDocument> ParseScene(const std::string& path, const Json& root, std::string* error = nullptr)
{
    std::string location = "root";
    try
    {
        if (!root.is_object())
        {
            throw std::invalid_argument("expected object");
        }
        SceneLayoutDesc scene;
        if (root.contains("nameBoard"))
        {
            location = "nameBoard";
            const auto& board = root.at("nameBoard");
            scene.nameBoard = {ReadNonNegative(board, "maxDistance"), ReadNonNegative(board, "fadeDistance")};
        }
        if (root.contains("postEffect"))
        {
            location = "postEffect";
            const auto& post = root.at("postEffect");
            scene.postEffect = {ReadStage(post.at("stage0")), ReadStage(post.at("stage1"))};
        }
        if (root.contains("background2D"))
        {
            location = "background2D";
            const auto& obj = root.at("background2D");
            auto& bg = scene.background2D;
            bg.enabled = obj.at("enabled").get<bool>();
            bg.texture = obj.at("texture").get<std::string>();
            const auto fit = obj.at("fit").get<std::string>();
            const auto it = std::ranges::find(BackgroundFitNames, fit);
            if (it == std::end(BackgroundFitNames))
            {
                throw std::invalid_argument("fit must be Cover, Contain or Stretch");
            }
            bg.fit = static_cast<BackgroundFit>(it - std::begin(BackgroundFitNames));
            if (bg.enabled || !bg.texture.empty())
            {
                const std::filesystem::path file(bg.texture);
                if (!file.has_filename() || file.has_root_path() ||
                    bg.texture.find_first_of("\\:") != std::string::npos ||
                    bg.texture.find('\0') != std::string::npos ||
                    std::ranges::find(file, "..") != file.end())
                {
                    throw std::invalid_argument("expected a relative background texture path");
                }
            }
        }
        if (root.contains("playArea"))
        {
            location = "playArea";
            const auto& area = root.at("playArea");
            auto corner = [&](const char* key) {
                const auto& p = area.at(key);
                if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number())
                {
                    throw std::invalid_argument("expected [x, z]");
                }
                return Vector3(p[0].get<float>(), 0, p[1].get<float>());
            };
            scene.playArea = PlayArea{corner("min"), corner("max")};
            if (!scene.playArea->Valid())
            {
                throw std::invalid_argument("expected finite min < max on X and Z");
            }
        }
        if (root.contains("ground"))
        {
            location = "ground";
            const auto& ground = root.at("ground");
            if (!ground.is_array())
            {
                throw std::invalid_argument("ground must be an array");
            }
            for (const auto& entry : ground)
            {
                location = "ground[" + std::to_string(scene.grounds.size()) + "]";
                scene.grounds.push_back(ReadGround(entry));
            }
        }
        if (root.contains("markers"))
        {
            location = "markers";
            std::unordered_set<std::string> ids;
            for (const auto& item : root.at("markers").get_ref<const Json::array_t&>())
            {
                location = "markers[" + std::to_string(scene.markers.size()) + "]";
                auto id = item.at("id").get<std::string>();
                if (id.find_first_not_of(" \t\r\n\f\v") == std::string::npos || id.find('\0') != std::string::npos)
                {
                    throw std::invalid_argument("invalid marker ID");
                }
                if (!ids.insert(id).second)
                {
                    throw std::invalid_argument("duplicate marker ID: " + id);
                }
                if (item.contains("yaw") && (!item.at("yaw").is_number() || !std::isfinite(item.at("yaw").get<float>())))
                {
                    throw std::invalid_argument("yaw must be a finite number");
                }
                location += " (" + id + ")";
                SceneMarker marker{id, ReadVector(item, "position"), item.value("yaw", 0.f)};
                if (item.contains("group"))
                {
                    marker.group = item.at("group").get<std::string>();
                    if (marker.group.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
                        marker.group.find('\0') != std::string::npos)
                    {
                        throw std::invalid_argument("invalid marker group");
                    }
                }
                if (item.contains("wait"))
                {
                    marker.wait = ReadNonNegative(item, "wait");
                }
                if (item.contains("route"))
                {
                    const auto& route = item.at("route");
                    auto& pathDesc = marker.route.emplace();
                    pathDesc.to = route.at("to").get<std::string>();
                    if (route.contains("period"))
                    {
                        pathDesc.period = ReadNonNegative(route, "period");
                    }
                    if (pathDesc.period == 0)
                    {
                        throw std::invalid_argument("route period must be positive");
                    }
                    if (route.contains("phase"))
                    {
                        if (!route.at("phase").is_number() || !std::isfinite(route.at("phase").get<float>()))
                        {
                            throw std::invalid_argument("route phase must be a finite number");
                        }
                        pathDesc.phase = route.at("phase").get<float>();
                    }
                }
                scene.markers.push_back(std::move(marker));
            }
            for (const auto& marker : scene.markers)
            {
                if (!marker.route)
                {
                    continue;
                }
                location = "markers (" + marker.id + ").route";
                const auto& to = marker.route->to;
                if (to == marker.id || !ids.contains(to))
                {
                    throw std::invalid_argument("invalid route destination: " + to);
                }
            }
        }
        location = "player";
        if (root.contains("player"))
        {
            const auto& player = root.at("player");
            scene.player = ReadPlacement(player, player.contains("type"));
            if (player.contains("type") && !StudioPaths::ValidId(scene.player->type))
            {
                throw std::invalid_argument("invalid player character ID");
            }
        }
        scene.particles = ReadPlacements(root, "particles", location);
        scene.staticObjects = ReadPlacements(root, "staticObjects", location);
        scene.companions = ReadPlacements(root, "companions", location);
        scene.npcs = ReadPlacements(root, "npcs", location);
        location = "capture targets";
        std::unordered_set<std::string> targets{"Player"};
        for (const auto* group : {&scene.staticObjects, &scene.companions, &scene.npcs})
        {
            for (const auto& item : *group)
            {
                if (!item.targetId.empty() && !targets.insert(item.targetId).second)
                {
                    throw std::invalid_argument("Duplicate targetId: " + item.targetId);
                }
            }
        }
        for (const auto& item : scene.staticObjects)
        {
            if (!targets.contains(item.captureTarget))
            {
                throw std::invalid_argument("Unknown captureTarget: " + item.captureTarget);
            }
        }
        for (const auto& npc : scene.npcs)
        {
            if (npc.patrolGroup.empty())
            {
                continue;
            }
            location = "npcs (" + npc.type + ").patrolGroup";
            if (std::ranges::distance(scene.Markers().Group(npc.patrolGroup)) < MarkerView::MinPatrolPoints)
            {
                throw std::invalid_argument("patrol requires two or more markers: " + npc.patrolGroup);
            }
        }
        if (root.contains("spawners"))
        {
            scene.spawners = ReadSpawners(root, location);
        }
        return SceneLayoutDocument{std::move(scene), path, root.dump()};
    }
    catch (const std::exception& e)
    {
        const auto reason = location + ": " + e.what();
        if (error)
        {
            *error = reason;
        }
        else
        {
            toy::LogError("[Scene] %s %s", path.c_str(), reason.c_str());
        }
        return std::nullopt;
    }
}

std::string SceneDirectory(const std::string& id, const std::string& assets)
{
    constexpr auto letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    if (id.find_first_of(letters) != 0 ||
        id.find_first_not_of(std::string(letters) + "_0123456789") != std::string::npos)
    {
        return {};
    }
    std::error_code ec;
    const bool studio = !assets.empty() && std::filesystem::is_directory(std::filesystem::path(assets) / StudioPaths::Root, ec);
    return (studio ? StudioPaths::Prefix(StudioPaths::Scenes) : std::string(StudioPaths::Scenes) + "/") + id + "/";
}

std::optional<SceneLayoutDocument> ParseSceneLayout(const std::string& path, const std::string& json, std::string& error)
{
    error.clear();
    try
    {
        return ParseScene(path, Json::parse(json), &error);
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return {};
    }
}

std::optional<SceneLayoutDocument> LoadSceneLayout(const std::string& path, std::string* error)
{
    std::string reason;
    std::ifstream input(path);
    std::optional<SceneLayoutDocument> result;
    if (input)
    {
        result = ParseSceneLayout(path, std::string(std::istreambuf_iterator<char>(input), {}), reason);
    }
    else
    {
        reason = "Cannot open layout";
    }
    if (error)
    {
        *error = reason;
    }
    else if (!result)
    {
        toy::LogError("[Scene] %s %s", path.c_str(), reason.c_str());
    }
    return result;
}

bool SaveSceneLayout(const SceneLayoutDocument& document, const std::string& json)
{
    const auto root = Json::parse(json, nullptr, false);
    if (root.is_discarded() || !ParseScene(document.path, root))
    {
        return false;
    }

    if (document.isNew)
    {
        return JsonHelper::CreateNewFile(document.path, root);
    }

    std::ifstream input(document.path);
    if (!input)
    {
        return false;
    }
    auto current = Json::parse(input, nullptr, false);
    input.close();
    if (current.is_discarded() || current.dump() != document.sourceJson)
    {
        return false;
    }

    return JsonHelper::ReplaceWithBackup(document.path, root);
}

std::optional<std::vector<SpawnerDesc>> LoadSpawners(const std::string& path)
{
    Json root;
    if (!JsonHelper::LoadFromFile(path, root))
    {
        return std::nullopt;
    }
    std::string location;
    try
    {
        return ReadSpawners(root, location);
    }
    catch (const std::exception& e)
    {
        toy::LogError("[Spawner] %s %s: %s", path.c_str(), location.c_str(), e.what());
        return std::nullopt;
    }
}

} // namespace toy::kit
