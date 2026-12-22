#include "../ProjectDefaultsJson.h"
#include "../JsonDocument.h"
#include "SceneLayoutValidation.h"
#include "SceneLayoutJson.h"
#include "../JsonKeys.h"
#include "Utils/Log.h"
#include "KitStudio/GearPaths.h"
#include "KitScene/SceneLayoutDocument.h"

#include <algorithm>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace toy::kit {
namespace {

using Json = nlohmann::json;

float ReadNumber(const Json& obj, const char* key)
{
    const auto& value = obj.at(key);
    if (!value.is_number())
    {
        throw std::invalid_argument(std::string(key) + " must be a number");
    }
    return value.get<float>();
}

SceneEffectStage ReadStage(const Json& value)
{
    SceneEffectStage stage;
    detail::CheckKeys(value, {"type", "intensity", "animation"});
    const auto name = value.at("type").get<std::string>();
    const auto it = std::find(std::begin(PostEffectNames), std::end(PostEffectNames), name);
    if (it == std::end(PostEffectNames))
    {
        throw std::invalid_argument("unknown postEffect type");
    }
    stage.effect.type = static_cast<PostEffectType>(it - std::begin(PostEffectNames));
    if (value.contains("animation"))
    {
        if (value.contains("intensity"))
        {
            throw std::invalid_argument("choose animation or intensity");
        }
        const auto& a = value.at("animation");
        detail::CheckKeys(a, {"start", "end", "duration", "loop", "pingPong"});
        stage.animate = true;
        stage.start = ReadNumber(a, "start");
        stage.end = ReadNumber(a, "end");
        stage.duration = ReadNumber(a, "duration");
        stage.loop = a.value("loop", stage.loop);
        stage.pingPong = a.value("pingPong", stage.pingPong);
    }
    else
    {
        stage.effect.intensity = ReadNumber(value, "intensity");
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
        if (!v.is_number())
        {
            throw std::invalid_argument(std::string(key) + " must contain numbers");
        }
    }
    return Vector3(values[0].get<float>(), values[1].get<float>(), values[2].get<float>());
}

Quaternion ReadRotation(const Json& obj)
{
    const auto& q = obj.at("rotation");
    if (!q.is_array() || q.size() != 4 || !std::ranges::all_of(q, [](const auto& v) { return v.is_number(); }))
    {
        throw std::invalid_argument("rotation requires [x,y,z,w]");
    }
    return Quaternion(q[0], q[1], q[2], q[3]);
}

PrimitiveDesc ReadPrimitive(const Json& item)
{
    PrimitiveDesc p;
    p.position = ReadVector(item, "position");
    if (item.contains("color")) p.color = ReadVector(item, "color");
    if (item.contains("rotation")) p.rotation = ReadRotation(item);
    if (item.contains("scale")) p.scale = ReadNumber(item, "scale");
    if (item.contains("shadow")) p.shadow = item.at("shadow").get<bool>();
    const auto mode = item.value("mode", std::string("Lit"));
    if (mode == "Wire") p.mode = PrimitiveDrawMode::Wire;
    else if (mode == "Unlit") p.mode = PrimitiveDrawMode::Unlit;
    else if (mode != "Lit") throw std::invalid_argument("mode must be Lit, Unlit or Wire");

    const auto shape = item.at("shape").get<std::string>();
    auto dimensions = item;
    for (const auto* key : {"shape", "position", "rotation", "scale", "color", "mode", "shadow"})
        dimensions.erase(key);
    auto number = [&](const char* key) { return ReadNumber(dimensions, key); };
    if (shape == "Box")
    {
        detail::CheckKeys(dimensions, {"size"});
        p.shape = primitive::Box{ReadVector(dimensions, "size")};
    }
    else if (shape == "Sphere")
    {
        detail::CheckKeys(dimensions, {"radius"});
        p.shape = primitive::Sphere{number("radius")};
    }
    else if (shape == "Plane")
    {
        detail::CheckKeys(dimensions, {"width", "depth"});
        p.shape = primitive::Plane{number("width"), number("depth")};
    }
    else if (shape == "Cylinder" || shape == "Cone" || shape == "Capsule")
    {
        detail::CheckKeys(dimensions, {"radius", "height"});
        const float r = number("radius"), h = number("height");
        if (shape == "Cylinder") p.shape = primitive::Cylinder{r, h};
        else if (shape == "Cone") p.shape = primitive::Cone{r, h};
        else p.shape = primitive::Capsule{r, h};
    }
    else if (shape == "Ring")
    {
        detail::CheckKeys(dimensions, {"innerRadius", "outerRadius"});
        p.shape = primitive::Ring{number("innerRadius"), number("outerRadius")};
    }
    else if (shape == "Grid")
    {
        detail::CheckKeys(dimensions, {"width", "depth", "xDivisions", "zDivisions"});
        auto count = [&](const char* key) {
            const auto& v = dimensions.at(key);
            if (!v.is_number_integer() || v < 1 || v > 512)
                throw std::invalid_argument(std::string(key) + " requires an integer in 1..512");
            return v.get<unsigned>();
        };
        p.shape = primitive::Grid{number("width"), number("depth"), count("xDivisions"), count("zDivisions")};
    }
    else throw std::invalid_argument("unknown primitive shape: " + shape);
    return p;
}

GroundDesc ReadGround(const Json& obj)
{
    GroundDesc ground;
    detail::CheckKeys(obj, {"terrain", "model", "position", "rotation", "scale", "axisScale", "collision", "playArea",
        "planeSize", "ocean", "cameraFloor", "color", "shallowColor", "waveStrength", "waveSpeed", "waveScale",
        "windAngle", "reflectionStrength", "sunGlitterStrength", "depthColor", "depthRange",
        "foamEnabled", "foamWidth", "foamSpeed", "foamStrength", "foamColor"});
    if (obj.contains("terrain") && (obj.contains("model") || obj.contains("planeSize")))
    {
        throw std::invalid_argument("terrain cannot be combined with model or planeSize");
    }
    if (obj.contains("planeSize"))
    {
        if (obj.contains("model"))
        {
            throw std::invalid_argument("planeSize cannot be combined with model");
        }
        ground.planeSize = ReadNumber(obj, "planeSize");
    }
    else
    {
        const bool generated = obj.contains("terrain");
        auto& file = generated ? ground.terrain : ground.model;
        file = obj.at(generated ? "terrain" : "model").get<std::string>();
        if (file.empty())
        {
            throw std::invalid_argument("empty ground path");
        }
    }
    if (obj.contains("cameraFloor"))
    {
        ground.cameraFloor = obj.at("cameraFloor").get<bool>();
    }
    ground.ocean = obj.value("ocean", ground.ocean);
    auto& sea = ground.oceanSettings;
    if (obj.contains("shallowColor"))
    {
        sea.shallowColor = ReadVector(obj, "shallowColor");
    }
    if (obj.contains("waveStrength"))
    {
        sea.waveStrength = ReadNumber(obj, "waveStrength");
    }
    if (obj.contains("waveSpeed"))
    {
        sea.waveSpeed = ReadNumber(obj, "waveSpeed");
    }
    if (obj.contains("waveScale"))
    {
        sea.waveScale = ReadNumber(obj, "waveScale");
    }
    if (obj.contains("windAngle"))
    {
        sea.windAngle = ReadNumber(obj, "windAngle");
    }
    if (obj.contains("reflectionStrength"))
    {
        sea.reflectionStrength = ReadNumber(obj, "reflectionStrength");
    }
    if (obj.contains("sunGlitterStrength"))
    {
        sea.sunGlitterStrength = ReadNumber(obj, "sunGlitterStrength");
    }
    auto& shore = sea.shore;
    shore.depthColor = obj.value("depthColor", shore.depthColor);
    shore.foamEnabled = obj.value("foamEnabled", shore.foamEnabled);
    if (obj.contains("depthRange"))
    {
        shore.depthRange = ReadNumber(obj, "depthRange");
    }
    if (obj.contains("foamWidth"))
    {
        shore.foamWidth = ReadNumber(obj, "foamWidth");
    }
    if (obj.contains("foamSpeed"))
    {
        shore.foamSpeed = ReadNumber(obj, "foamSpeed");
    }
    if (obj.contains("foamStrength"))
    {
        shore.foamStrength = ReadNumber(obj, "foamStrength");
    }
    if (obj.contains("foamColor"))
    {
        shore.foamColor = ReadVector(obj, "foamColor");
    }
    if (obj.contains("color"))
    {
        ground.planeColor = ReadVector(obj, "color");
    }
    if (obj.contains("position"))
    {
        ground.position = ReadVector(obj, "position");
    }
    if (obj.contains("rotation"))
    {
        ground.rotation = ReadRotation(obj);
    }
    if (obj.contains("scale"))
    {
        ground.scale = ReadNumber(obj, "scale");
    }
    if (obj.contains("axisScale"))
    {
        ground.axisScale = ReadVector(obj, "axisScale");
    }
    if (obj.contains("collision"))
    {
        ground.collision = obj.at("collision").get<bool>();
    }
    if (obj.contains("playArea"))
    {
        const auto area = obj.at("playArea").get<std::string>();
        if (area != "Auto" && area != "None")
        {
            throw std::invalid_argument("expected Auto or None");
        }
        ground.autoPlayArea = area == "Auto";
    }
    return ground;
}

SpawnPointDesc ReadPoint(const Json& obj)
{
    SpawnPointDesc point;
    detail::CheckKeys(obj, {"position", "onTop", "radius", "maxAlive", "respawnDelaySec"});
    point.position = ReadVector(obj, "position");
    point.onTop = obj.at("onTop").get<bool>();
    if (obj.contains("maxAlive"))
    {
        const auto& count = obj.at("maxAlive");
        if (!count.is_number_unsigned())
        {
            throw std::invalid_argument("maxAlive must be a positive integer");
        }
        point.maxAlive = count.get<size_t>();
    }
    if (obj.contains("radius"))
    {
        point.radius = ReadNumber(obj, "radius");
    }
    if (obj.contains("respawnDelaySec"))
    {
        point.respawnDelaySec = ReadNumber(obj, "respawnDelaySec");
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
        detail::CheckKeys(entry, {"type", "points", "respawnDelaySec"});
        desc.type = entry.at("type").get<std::string>();
        if (entry.contains("respawnDelaySec"))
        {
            desc.respawnDelaySec = ReadNumber(entry, "respawnDelaySec");
        }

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

PlacementDesc ReadPlacement(const Json& obj, bool typed)
{
    PlacementDesc item;
    detail::CheckKeys(obj, {"position", "type", "scale", "rotation", "onTop", "patrolGroup", "patrolSpeed", "targetId",
        "captureId", "captureTarget", "worldSurface"});
    if (typed)
    {
        item.type = obj.at("type").get<std::string>();
    }
    item.position = ReadVector(obj, "position");
    item.onTop = obj.value("onTop", item.onTop);
    if (obj.contains("rotation"))
    {
        item.rotation = ReadRotation(obj);
    }
    if (obj.contains("scale"))
    {
        item.scale = ReadNumber(obj, "scale");
    }
    // 配置の種類に応じた制約は C++ と同じ検証に委ねる。
    auto readId = [&](const char* key, std::string& id) {
        if (!obj.contains(key)) return;
        id = obj.at(key).get<std::string>();
        if (id.empty()) throw std::invalid_argument(std::string("Invalid ") + key);
    };
    readId("patrolGroup", item.patrolGroup);
    readId("targetId", item.targetId);
    readId("captureId", item.captureId);
    if (obj.contains("patrolSpeed"))
    {
        item.patrolSpeed = ReadNumber(obj, "patrolSpeed");
    }
    item.captureTarget = obj.value("captureTarget", item.captureTarget);
    if (obj.contains("worldSurface"))
    {
        item.worldSurface = obj.at("worldSurface").get<bool>();
    }
    return item;
}

std::vector<PlacementDesc> ReadPlacements(const Json& root, const char* key, std::string& location)
{
    std::vector<PlacementDesc> result;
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
        result.push_back(ReadPlacement(entry, true));
    }
    return result;
}

} // namespace

const MarkerDesc* MarkerView::Find(std::string_view id) const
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

const MarkerDesc* MarkerView::Destination(const MarkerDesc& start) const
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
SceneLayoutDesc detail::DecodeSceneLayout(const Json& root)
{
    std::string location = "root";
    try
    {
        SceneLayoutDesc scene;
        detail::CheckKeys(root, {"nameBoard", "postEffect", "background2D", "playArea", "ground", "markers", "player",
            "particles", "staticObjects", "companions", "npcs", "spawners", "primitives"});
        if (root.contains("nameBoard"))
        {
            location = "nameBoard";
            const auto& board = root.at("nameBoard");
            detail::CheckKeys(board, {"maxDistance", "fadeDistance"});
            scene.nameBoard = {ReadNumber(board, "maxDistance"), ReadNumber(board, "fadeDistance")};
        }
        if (root.contains("postEffect"))
        {
            location = "postEffect";
            const auto& post = root.at("postEffect");
            detail::CheckKeys(post, {"stage0", "stage1"});
            scene.postEffect = {ReadStage(post.at("stage0")), ReadStage(post.at("stage1"))};
        }
        if (root.contains("background2D"))
        {
            location = "background2D";
            const auto& obj = root.at("background2D");
            detail::CheckKeys(obj, {"enabled", "texture", "fit"});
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
        }
        if (root.contains("playArea"))
        {
            location = "playArea";
            const auto& area = root.at("playArea");
            detail::CheckKeys(area, {"min", "max"});
            auto corner = [&](const char* key) {
                const auto& p = area.at(key);
                if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number())
                {
                    throw std::invalid_argument("expected [x, z]");
                }
                return Vector3(p[0].get<float>(), 0, p[1].get<float>());
            };
            scene.playArea = PlayArea{corner("min"), corner("max")};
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
        if (root.contains("primitives"))
        {
            location = "primitives";
            for (const auto& item : root.at("primitives").get_ref<const Json::array_t&>())
            {
                location = "primitives[" + std::to_string(scene.primitives.size()) + "]";
                scene.primitives.push_back(ReadPrimitive(item));
            }
        }
        if (root.contains("markers"))
        {
            location = "markers";
            for (const auto& item : root.at("markers").get_ref<const Json::array_t&>())
            {
                location = "markers[" + std::to_string(scene.markers.size()) + "]";
                auto id = item.at("id").get<std::string>();
                detail::CheckKeys(item, {"id", "position", "yaw", "group", "wait", "route"});
                location += " (" + id + ")";
                MarkerDesc marker{id, ReadVector(item, "position")};
                if (item.contains("yaw"))
                {
                    marker.yaw = ReadNumber(item, "yaw");
                }
                if (item.contains("group"))
                {
                    marker.group = item.at("group").get<std::string>();
                    if (marker.group.empty())
                    {
                        throw std::invalid_argument("invalid marker group");
                    }
                }
                if (item.contains("wait"))
                {
                    marker.wait = ReadNumber(item, "wait");
                }
                if (item.contains("route"))
                {
                    const auto& route = item.at("route");
                    detail::CheckKeys(route, {"to", "period", "phase"});
                    auto& pathDesc = marker.route.emplace();
                    pathDesc.to = route.at("to").get<std::string>();
                    if (route.contains("period"))
                    {
                        pathDesc.period = ReadNumber(route, "period");
                    }
                    if (route.contains("phase"))
                    {
                        pathDesc.phase = ReadNumber(route, "phase");
                    }
                }
                scene.markers.push_back(std::move(marker));
            }
        }
        location = "player";
        if (root.contains("player"))
        {
            const auto& player = root.at("player");
            scene.player = ReadPlacement(player, player.contains("type"));
            if (player.contains("type") && scene.player->type.empty())
            {
                throw std::invalid_argument("empty type");
            }
        }
        scene.particles = ReadPlacements(root, "particles", location);
        scene.staticObjects = ReadPlacements(root, "staticObjects", location);
        scene.companions = ReadPlacements(root, "companions", location);
        scene.npcs = ReadPlacements(root, "npcs", location);
        if (root.contains("spawners"))
        {
            scene.spawners = ReadSpawners(root, location);
        }
        detail::ValidateSceneLayout(scene, location);
        return scene;
    }
    catch (const std::exception& e)
    {
        throw std::invalid_argument(location + ": " + e.what());
    }
}

SceneLayoutDesc ParseSceneLayout(const std::string& json)
{
    return detail::DecodeSceneLayout(Json::parse(json));
}

std::string SceneLayoutJson(const SceneLayoutDesc& scene)
{
    return detail::EncodeSceneLayout(scene).dump(2) + "\n";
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
    const bool studio = !assets.empty() && std::filesystem::is_directory(std::filesystem::path(assets) / GearPaths::Root, ec);
    return (studio ? GearPaths::Prefix(GearPaths::Scenes) : std::string(GearPaths::Scenes) + "/") + id + "/";
}

std::optional<SceneLayoutDocument> ParseSceneLayoutDocument(const std::string& path, const std::string& json, std::string& error)
{
    error.clear();
    try
    {
        const auto root = Json::parse(json);
        return SceneLayoutDocument{detail::DecodeSceneLayout(root), path, root.dump()};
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
        result = ParseSceneLayoutDocument(path, std::string(std::istreambuf_iterator<char>(input), {}), reason);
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

bool SaveSceneLayout(const SceneLayoutDocument& document, const SceneLayoutDesc& scene)
{
    Json root;
    try
    {
        root = detail::EncodeSceneLayout(scene);
    }
    catch (const std::exception& e)
    {
        toy::LogError("[Scene] %s %s", document.path.c_str(), e.what());
        return false;
    }

    if (document.isNew)
    {
        return JsonHelper::CreateNewFile(document.path, root);
    }

    return detail::ReplaceJsonIfUnchanged(document.path, document.sourceJson, root);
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
        auto result = ReadSpawners(root, location);
        detail::ValidateSpawners(result, location);
        return result;
    }
    catch (const std::exception& e)
    {
        toy::LogError("[Spawner] %s %s: %s", path.c_str(), location.c_str(), e.what());
        return std::nullopt;
    }
}

} // namespace toy::kit
