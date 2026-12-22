#pragma once

#include "SceneLayoutValidation.h"
#include "Utils/JsonHelper.h"

namespace toy::kit::detail {

inline nlohmann::json LayoutVector(const Vector3& v)
{
    return {v.x, v.y, v.z};
}

inline nlohmann::json LayoutRotation(const Quaternion& q)
{
    return {q.x, q.y, q.z, q.w};
}

inline nlohmann::json EncodeGround(const GroundDesc& ground)
{
    nlohmann::json item = {{"position", LayoutVector(ground.position)}};
    if (ground.collision)
    {
        item["collision"] = *ground.collision;
    }
    if (ground.autoPlayArea)
    {
        item["playArea"] = *ground.autoPlayArea ? "Auto" : "None";
    }
    if (!ground.planeSize)
    {
        if (ground.terrain.empty())
        {
            item["model"] = ground.model;
        }
        else
        {
            item["terrain"] = ground.terrain;
        }
        item["scale"] = ground.scale;
        item["axisScale"] = LayoutVector(ground.axisScale);
        item["rotation"] = LayoutRotation(ground.rotation);
        return item;
    }

    item["planeSize"] = *ground.planeSize;
    if (ground.cameraFloor)
    {
        item["cameraFloor"] = *ground.cameraFloor;
    }
    if (ground.planeColor)
    {
        item["color"] = LayoutVector(*ground.planeColor);
    }
    // 通常平面に戻しても、編集した海の設定は保持する。
    const auto& sea = ground.oceanSettings;
    const auto& shore = sea.shore;
    const GroundDesc defaults;
    const auto& base = defaults.oceanSettings;
    auto field = [&](const char* key, auto value, auto initial) {
        if (value != initial)
        {
            item[key] = value;
        }
    };
    field("ocean", ground.ocean, defaults.ocean);
    field("shallowColor", LayoutVector(sea.shallowColor), LayoutVector(base.shallowColor));
    field("waveStrength", sea.waveStrength, base.waveStrength);
    field("waveSpeed", sea.waveSpeed, base.waveSpeed);
    field("waveScale", sea.waveScale, base.waveScale);
    field("windAngle", sea.windAngle, base.windAngle);
    field("reflectionStrength", sea.reflectionStrength, base.reflectionStrength);
    field("sunGlitterStrength", sea.sunGlitterStrength, base.sunGlitterStrength);
    field("depthColor", shore.depthColor, base.shore.depthColor);
    field("depthRange", shore.depthRange, base.shore.depthRange);
    field("foamEnabled", shore.foamEnabled, base.shore.foamEnabled);
    field("foamWidth", shore.foamWidth, base.shore.foamWidth);
    field("foamSpeed", shore.foamSpeed, base.shore.foamSpeed);
    field("foamStrength", shore.foamStrength, base.shore.foamStrength);
    field("foamColor", LayoutVector(shore.foamColor), LayoutVector(base.shore.foamColor));
    return item;
}

inline nlohmann::json EncodePrimitive(const PrimitiveDesc& p)
{
    nlohmann::json item = {{"position", LayoutVector(p.position)}, {"rotation", LayoutRotation(p.rotation)},
                           {"color", LayoutVector(p.color)}, {"scale", p.scale}, {"shadow", p.shadow}};
    item["mode"] = p.mode == PrimitiveDrawMode::Wire ? "Wire" :
                   p.mode == PrimitiveDrawMode::Unlit ? "Unlit" : "Lit";
    std::visit([&](const auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            item["shape"] = "Box";
            item["size"] = LayoutVector(shape.size);
        }
        else if constexpr (std::is_same_v<T, primitive::Plane> || std::is_same_v<T, primitive::Grid>)
        {
            item["width"] = shape.width;
            item["depth"] = shape.depth;
            if constexpr (std::is_same_v<T, primitive::Grid>)
            {
                item["shape"] = "Grid";
                item["xDivisions"] = shape.xDivisions;
                item["zDivisions"] = shape.zDivisions;
            }
            else item["shape"] = "Plane";
        }
        else if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            item["shape"] = "Ring";
            item["innerRadius"] = shape.innerRadius;
            item["outerRadius"] = shape.outerRadius;
        }
        else
        {
            item["radius"] = shape.radius;
            if constexpr (std::is_same_v<T, primitive::Sphere>) item["shape"] = "Sphere";
            else
            {
                item["height"] = shape.height;
                if constexpr (std::is_same_v<T, primitive::Cylinder>) item["shape"] = "Cylinder";
                else if constexpr (std::is_same_v<T, primitive::Cone>) item["shape"] = "Cone";
                else item["shape"] = "Capsule";
            }
        }
    }, p.shape);
    return item;
}

inline void EncodeStage(nlohmann::json& root, const SceneLayoutDesc& scene)
{
    if (scene.playArea)
    {
        const auto& area = *scene.playArea;
        root["playArea"] = {{"min", {area.min.x, area.min.z}}, {"max", {area.max.x, area.max.z}}};
    }
    for (const auto& p : scene.primitives)
    {
        root["primitives"].push_back(EncodePrimitive(p));
    }
    for (const auto& ground : scene.grounds)
    {
        root["ground"].push_back(EncodeGround(ground));
    }
}

inline nlohmann::json EncodePlacement(const PlacementDesc& p)
{
    nlohmann::json item = {{"position", LayoutVector(p.position)}, {"rotation", LayoutRotation(p.rotation)},
                           {"onTop", p.onTop}};
    if (!p.type.empty())
    {
        item["type"] = p.type;
    }
    if (p.scale)
    {
        item["scale"] = *p.scale;
    }
    if (!p.patrolGroup.empty())
    {
        item["patrolGroup"] = p.patrolGroup;
        item["patrolSpeed"] = p.patrolSpeed;
    }
    if (!p.targetId.empty())
    {
        item["targetId"] = p.targetId;
    }
    if (p.type.starts_with("Capture/"))
    {
        item["captureTarget"] = p.captureTarget;
        if (p.worldSurface)
        {
            item["worldSurface"] = *p.worldSurface;
        }
        if (!p.captureId.empty())
        {
            item["captureId"] = p.captureId;
        }
    }
    return item;
}

inline void EncodePlacements(nlohmann::json& root, const SceneLayoutDesc& scene)
{
    if (scene.player)
    {
        root["player"] = EncodePlacement(*scene.player);
    }
    auto group = [&](const char* key, const auto& items) {
        for (const auto& item : items)
        {
            root[key].push_back(EncodePlacement(item));
        }
    };
    group("staticObjects", scene.staticObjects);
    group("particles", scene.particles);
    group("companions", scene.companions);
    group("npcs", scene.npcs);
    for (const auto& marker : scene.markers)
    {
        nlohmann::json item = {{"id", marker.id}, {"position", LayoutVector(marker.position)},
                               {"yaw", marker.yaw}, {"wait", marker.wait}};
        if (!marker.group.empty())
        {
            item["group"] = marker.group;
        }
        if (marker.route)
        {
            const auto& route = *marker.route;
            item["route"] = {{"to", route.to}, {"period", route.period}, {"phase", route.phase}};
        }
        root["markers"].push_back(std::move(item));
    }
}

inline void EncodeSpawners(nlohmann::json& root, const SceneLayoutDesc& scene)
{
    for (const auto& spawner : scene.spawners)
    {
        nlohmann::json group = {{"type", spawner.type}, {"points", nlohmann::json::array()}};
        if (spawner.respawnDelaySec != SpawnerDesc{}.respawnDelaySec)
        {
            group["respawnDelaySec"] = spawner.respawnDelaySec;
        }
        for (const auto& point : spawner.points)
        {
            nlohmann::json item = {{"position", LayoutVector(point.position)}, {"onTop", point.onTop},
                                   {"radius", point.radius}, {"maxAlive", point.maxAlive}};
            if (point.respawnDelaySec)
            {
                item["respawnDelaySec"] = *point.respawnDelaySec;
            }
            group["points"].push_back(std::move(item));
        }
        root["spawners"].push_back(std::move(group));
    }
}

inline nlohmann::json EncodeEffect(const SceneEffectStage& s)
{
    nlohmann::json value = {{"type", PostEffectNames[static_cast<int>(s.effect.type)]}};
    if (s.animate)
    {
        value["animation"] = {{"start", s.start}, {"end", s.end}, {"duration", s.duration},
                              {"loop", s.loop}, {"pingPong", s.pingPong}};
    }
    else
    {
        value["intensity"] = s.effect.intensity;
    }
    return value;
}

inline nlohmann::json EncodeSceneLayout(const SceneLayoutDesc& scene)
{
    std::string location;
    ValidateSceneLayout(scene, location);
    const auto& board = scene.nameBoard;
    const auto& bg = scene.background2D;
    nlohmann::json root = {
        {"nameBoard", {{"maxDistance", board.maxDistance}, {"fadeDistance", board.fadeDistance}}},
        {"postEffect", {{"stage0", EncodeEffect(scene.postEffect[0])}, {"stage1", EncodeEffect(scene.postEffect[1])}}},
        {"background2D", {{"enabled", bg.enabled}, {"texture", bg.texture}, {"fit", BackgroundFitNames[static_cast<int>(bg.fit)]}}}
    };
    EncodeStage(root, scene);
    EncodePlacements(root, scene);
    EncodeSpawners(root, scene);
    return root;
}

} // namespace toy::kit::detail
