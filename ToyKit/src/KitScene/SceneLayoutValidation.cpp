#include "SceneLayoutValidation.h"
#include "KitCore/DefinitionPaths.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <unordered_set>

namespace toy::kit {
std::string SceneLayoutDesc::NextTargetId(std::string type) const
{
    constexpr std::string_view prefix = "Object/";
    if (type.starts_with(prefix))
    {
        type.erase(0, prefix.size());
    }
    if (!DefinitionPaths::ValidId(type))
    {
        type = "Target";
    }
    std::unordered_set<std::string> used;
    for (const auto* items : {&npcs, &companions, &staticObjects})
    {
        for (const auto& item : *items)
        {
            used.insert(item.targetId);
        }
    }
    for (size_t n = 1; ; ++n)
    {
        auto id = type + std::to_string(n);
        if (!used.contains(id))
        {
            return id;
        }
    }
}
} // namespace toy::kit

namespace toy::kit::detail {
namespace {

void Require(bool valid, const std::string& reason)
{
    if (!valid)
    {
        throw std::invalid_argument(reason);
    }
}

void Number(float value, const char* key, bool positive = false)
{
    if (!std::isfinite(value) || (positive ? value <= 0 : value < 0))
    {
        throw std::invalid_argument(std::string(key) + (positive ? " must be positive" : " must be a finite non-negative number"));
    }
}

void Vector(const Vector3& v, const char* key)
{
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
    {
        throw std::invalid_argument(std::string(key) + " must contain finite numbers");
    }
}

void Transform(const Vector3& position, const Quaternion& q)
{
    Vector(position, "position");
    Require(std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w),
            "rotation must contain finite numbers");
    const float normSq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    Require(std::isfinite(normSq) && normSq > 1e-10f, "invalid rotation quaternion length");
}

bool RelativeAsset(const std::string& file)
{
    const std::filesystem::path path(file);
    return path.has_filename() && !path.has_root_path() && file.find_first_of("\\:") == std::string::npos &&
           file.find('\0') == std::string::npos && std::ranges::find(path, "..") == path.end();
}

void Ground(const GroundDesc& g)
{
    Transform(g.position, g.rotation);
    Number(g.scale, "scale", true);
    Vector(g.axisScale, "axisScale");
    Require(g.axisScale.x > 0 && g.axisScale.y > 0 && g.axisScale.z > 0, "axisScale must be positive");
    if (!g.planeSize)
    {
        Require(!g.cameraFloor.has_value(), "cameraFloor requires planeSize");
        Require(!g.ocean, "ocean requires planeSize");
        Require(!g.planeColor, "color requires planeSize");
        Require(g.oceanSettings == OceanSettings{}, "oceanSettings requires planeSize");
        Require(g.terrain.empty() || g.model.empty(), "terrain cannot be combined with model or planeSize");
        Require(g.terrain.empty() || DefinitionPaths::ValidTerrainPath(g.terrain), "expected Definitions/Terrain/<ID>.terrain.json");
        Require(RelativeAsset(g.terrain.empty() ? g.model : g.terrain), "expected a relative mesh path within the asset mount");
        return;
    }
    Require(g.model.empty() && g.terrain.empty() && g.scale == 1 && g.axisScale == Vector3(1,1,1) &&
            g.rotation.x == 0 && g.rotation.y == 0 && g.rotation.z == 0 && std::abs(g.rotation.w) == 1,
            "planeSize cannot be combined with terrain, model, rotation or scale");
    Number(*g.planeSize, "planeSize", true);
    Vector(g.ResolvePlaneColor(), "color");
    const auto& sea = g.oceanSettings;
    Vector(sea.shallowColor, "shallowColor");
    Number(sea.waveStrength, "waveStrength");
    Number(sea.waveSpeed, "waveSpeed");
    Number(sea.waveScale, "waveScale", true);
    Require(std::isfinite(sea.windAngle), "windAngle must be a finite angle in degrees");
    Require(sea.reflectionStrength >= 0 && sea.reflectionStrength <= 1, "reflectionStrength must be between 0 and 1");
    Number(sea.sunGlitterStrength, "sunGlitterStrength");
    const auto& shore = sea.shore;
    Number(shore.depthRange, "depthRange", true);
    Number(shore.foamWidth, "foamWidth", true);
    Number(shore.foamSpeed, "foamSpeed");
    Require(shore.foamStrength >= 0 && shore.foamStrength <= 1, "foamStrength must be between 0 and 1");
    Vector(shore.foamColor, "foamColor");
}

bool ValidName(const std::string& name)
{
    return name.find_first_not_of(" \t\r\n\f\v") != std::string::npos && name.find('\0') == std::string::npos;
}

void Markers(const std::vector<MarkerDesc>& markers, std::string& location)
{
    std::unordered_set<std::string> ids;
    for (size_t i = 0; i < markers.size(); ++i)
    {
        const auto& m = markers[i];
        location = "markers[" + std::to_string(i) + "]";
        Require(ValidName(m.id), "invalid marker ID");
        Require(ids.insert(m.id).second, "duplicate marker ID: " + m.id);
        location += " (" + m.id + ")";
        Vector(m.position, "position");
        Require(std::isfinite(m.yaw), "yaw must be a finite number");
        Require(m.group.empty() || ValidName(m.group), "invalid marker group");
        Number(m.wait, "wait");
        if (m.route)
        {
            Number(m.route->period, "route period", true);
            Require(std::isfinite(m.route->phase), "route phase must be a finite number");
        }
    }
    for (const auto& m : markers)
    {
        if (m.route)
        {
            location = "markers (" + m.id + ").route";
            const auto& to = m.route->to;
            Require(to != m.id && ids.contains(to), "invalid route destination: " + to);
        }
    }
}

void Placement(const PlacementDesc& item, std::string_view key)
{
    const PlacementDesc defaults;
    Require(key == "npcs" || item.patrolGroup.empty(), "patrolGroup requires an NPC");
    Require(!item.patrolGroup.empty() || item.patrolSpeed == defaults.patrolSpeed,
            "patrolSpeed requires patrolGroup");
    const bool capture = key == "staticObjects" && item.type.starts_with("Capture/");
    Require(item.playSoundOnSpawn || (key == "staticObjects" && item.type.starts_with("Object/")),
            "playSoundOnSpawn requires a placed Object");
    Require(capture || !item.worldSurface.has_value(), "worldSurface requires a capture");
    Require(capture || item.captureTarget == defaults.captureTarget, "captureTarget requires a capture");
    Require(capture || item.captureId.empty(), "captureId requires a capture");
    Require(key != "player" || item.targetId.empty(), "Invalid targetId on player");
    Transform(item.position, item.rotation);
    if (item.scale)
    {
        Number(*item.scale, "scale", true);
    }
}

void Placements(const SceneLayoutDesc& scene, std::string& location)
{
    if (scene.player)
    {
        location = "player";
        Placement(*scene.player, location);
        Require(scene.player->type.empty() || DefinitionPaths::ValidId(scene.player->type), "invalid player character ID");
    }
    std::unordered_set<std::string> targets{"Player"}, captures;
    auto check = [&](const std::vector<PlacementDesc>& entries, std::string_view key) {
        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& item = entries[i];
            location = std::string(key) + "[" + std::to_string(i) + "]";
            Require(!item.type.empty(), "empty type");
            Placement(item, key);
            if (!item.targetId.empty())
            {
                Require(DefinitionPaths::ValidId(item.targetId) && item.targetId != "Player" &&
                        !item.type.starts_with("Capture/") && key != "particles", "Invalid targetId");
                Require(targets.insert(item.targetId).second, "Duplicate targetId: " + item.targetId);
            }
            if (!item.captureId.empty())
            {
                Require(DefinitionPaths::ValidId(item.captureId), "Invalid captureId");
                Require(captures.insert(item.captureId).second, "Duplicate captureId: " + item.captureId);
            }
            if (!item.patrolGroup.empty())
            {
                Number(item.patrolSpeed, "patrolSpeed", true);
                location = "npcs (" + item.type + ").patrolGroup";
                Require(std::ranges::distance(scene.Markers().Group(item.patrolGroup)) >= MarkerView::MinPatrolPoints,
                        "patrol requires two or more markers: " + item.patrolGroup);
            }
        }
    };
    check(scene.particles, "particles");
    check(scene.staticObjects, "staticObjects");
    check(scene.companions, "companions");
    check(scene.npcs, "npcs");
    location = "capture targets";
    for (const auto& item : scene.staticObjects)
    {
        Require(targets.contains(item.captureTarget), "Unknown captureTarget: " + item.captureTarget);
    }
}

} // namespace

void ValidatePrimitive(const PrimitiveDesc& p, const Vector3& position, const Quaternion& q, float scale)
{
    Transform(position, q);
    Number(scale, "scale", true);
    Vector(p.color, "color");
    Require(p.color.x >= 0 && p.color.y >= 0 && p.color.z >= 0, "negative color");
    Require(p.mode == PrimitiveDrawMode::Lit || p.mode == PrimitiveDrawMode::Unlit ||
            p.mode == PrimitiveDrawMode::Wire, "unknown primitive mode");
    std::visit([](const auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            Vector(shape.size, "size");
            Require(shape.size.x > 0 && shape.size.y > 0 && shape.size.z > 0, "size must be positive");
        }
        else if constexpr (std::is_same_v<T, primitive::Plane> || std::is_same_v<T, primitive::Grid>)
        {
            Number(shape.width, "width", true);
            Number(shape.depth, "depth", true);
            if constexpr (std::is_same_v<T, primitive::Grid>)
            {
                Require(shape.xDivisions > 0 && shape.xDivisions <= 512 &&
                        shape.zDivisions > 0 && shape.zDivisions <= 512, "grid divisions must be 1..512");
            }
        }
        else if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            Number(shape.innerRadius, "innerRadius");
            Number(shape.outerRadius, "outerRadius", true);
            Require(shape.innerRadius < shape.outerRadius, "innerRadius must be smaller than outerRadius");
        }
        else
        {
            Number(shape.radius, "radius", true);
            if constexpr (!std::is_same_v<T, primitive::Sphere>)
            {
                Number(shape.height, "height", true);
            }
            if constexpr (std::is_same_v<T, primitive::Capsule>)
            {
                Require(shape.height / 2 >= shape.radius, "capsule height must include both ends");
            }
        }
    }, p.shape);
}

void ValidateSpawners(const std::vector<SpawnerDesc>& spawners, std::string& location)
{
    std::unordered_set<std::string> ids;
    for (size_t i = 0; i < spawners.size(); ++i)
    {
        const auto& spawner = spawners[i];
        const auto prefix = "spawners[" + std::to_string(i) + "]";
        location = prefix;
        Require(spawner.id.empty() || (DefinitionPaths::ValidId(spawner.id) && ids.insert(spawner.id).second),
                "Invalid or duplicate spawner ID: " + spawner.id);
        Require(!spawner.type.empty(), "empty type");
        Number(spawner.respawnDelaySec, "respawnDelaySec");
        for (size_t j = 0; j < spawner.points.size(); ++j)
        {
            location = prefix + ".points[" + std::to_string(j) + "]";
            const auto& point = spawner.points[j];
            Vector(point.position, "position");
            Require(point.maxAlive > 0, "maxAlive must be a positive integer");
            Number(point.radius, "radius");
            if (point.respawnDelaySec)
            {
                Number(*point.respawnDelaySec, "respawnDelaySec");
            }
        }
    }
}

void ValidateSceneLayout(const SceneLayoutDesc& scene, std::string& location)
{
    location = "nameBoard";
    Number(scene.nameBoard.maxDistance, "maxDistance");
    Number(scene.nameBoard.fadeDistance, "fadeDistance");
    location = "postEffect";
    for (const auto& stage : scene.postEffect)
    {
        Require(static_cast<size_t>(stage.effect.type) < std::size(PostEffectNames), "unknown postEffect type");
        auto intensity = [](float v) { Require(v >= 0 && v <= 1, "postEffect intensity must be between 0 and 1"); };
        if (stage.animate)
        {
            intensity(stage.start);
            intensity(stage.end);
            Number(stage.duration, "postEffect duration", true);
        }
        else
        {
            intensity(stage.effect.intensity);
        }
    }
    location = "background2D";
    const auto& bg = scene.background2D;
    Require(static_cast<size_t>(bg.fit) < std::size(BackgroundFitNames), "fit must be Cover, Contain or Stretch");
    Require((!bg.enabled && bg.texture.empty()) || RelativeAsset(bg.texture), "expected a relative background texture path");
    location = "capturePresets";
    std::unordered_set<std::string> captures;
    for (const auto& id : scene.capturePresets)
    {
        Require(DefinitionPaths::ValidId(id) && captures.insert(id).second, "invalid or duplicate capture preset: " + id);
    }
    if (const auto& color = scene.boundaryColor)
    {
        location = "boundaryColor";
        for (float component : {color->x, color->y, color->z})
        {
            Require(component >= 0 && component <= 1, "expected RGB components in [0,1]");
        }
    }
    if (const auto& style = scene.dialogueStyle)
    {
        location = "dialogueStyle";
        Require(style->fontSize > 0 && style->fontSize <= 256, "expected font size in [1,256]");
        Number(style->choiceWidth, "choiceWidth", true);
    }
    location = "playArea";
    Require(!scene.playArea || scene.playArea->Valid(), "expected finite min < max on X and Z");
    for (size_t i = 0; i < scene.grounds.size(); ++i)
    {
        location = "ground[" + std::to_string(i) + "]";
        Ground(scene.grounds[i]);
    }
    Markers(scene.markers, location);
    Placements(scene, location);
    if (const auto& camera = scene.fixedCamera)
    {
        location = "fixedCamera";
        auto* eye = scene.FindMarker(camera->eye);
        auto* target = scene.FindMarker(camera->target);
        Require(!scene.staging && eye && target && !(eye->position - target->position).IsZero(),
                "Expected distinct fixed camera markers without dialogue staging");
    }
    if (const auto& s = scene.staging)
    {
        location = "staging";
        const auto placed = [&](const std::string& id) {
            return !id.empty() && std::ranges::find(scene.npcs, id, &PlacementDesc::targetId) != scene.npcs.end();
        };
        Require(s->first != s->second && placed(s->first) && placed(s->second),
                "Expected two distinct NPC target IDs");
        auto* eye = scene.FindMarker(s->eye);
        auto* target = scene.FindMarker(s->target);
        Require(eye && target && !(eye->position - target->position).IsZero(), "Invalid opening camera markers");
        Number(s->duration, "duration");
    }
    ValidateSpawners(scene.spawners, location);
    location = "dropPools";
    ValidateDropPools(scene.spawners, scene.dropPools);
}

} // namespace toy::kit::detail
