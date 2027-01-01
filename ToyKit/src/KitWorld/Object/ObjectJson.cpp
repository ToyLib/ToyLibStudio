#include "../../JsonDocument.h"
#include "../Particle/ParticleCodec.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitGameplay/Item/ItemJson.h"
#include "../Light/LocalLightCodec.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Utils/JsonHelper.h"
#include "../../JsonKeys.h"
#include "../../KitGameplay/Interaction/InteractionJson.h"
#include <fstream>
#include <cmath>

namespace toy::kit {
namespace {
using Json = nlohmann::json;

void Check(bool valid, const char* key)
{
    if (!valid)
    {
        throw std::invalid_argument(key);
    }
}

PrimitiveDesc ReadPrimitive(const Json& item, const auto& xyz, const auto& scalar)
{
    PrimitiveDesc p;
    if (item.contains("color"))
    {
        p.color = xyz(item.at("color"));
    }
    const auto mode = item.value("mode", std::string("Lit"));
    if (mode == "Wire")
    {
        p.mode = PrimitiveDrawMode::Wire;
    }
    else if (mode == "Unlit")
    {
        p.mode = PrimitiveDrawMode::Unlit;
    }
    else if (mode != "Lit")
    {
        throw std::invalid_argument("mode must be Lit, Unlit or Wire");
    }

    const auto shape = item.at("shape").get<std::string>();
    auto dimensions = item;
    for (const auto* key : {"shape", "color", "mode"})
    {
        dimensions.erase(key);
    }
    auto number = [&](const char* key) { return scalar(dimensions.at(key)); };
    if (shape == "Box")
    {
        detail::CheckKeys(dimensions, {"size"});
        p.shape = primitive::Box{xyz(dimensions.at("size"))};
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
        if (shape == "Cylinder")
        {
            p.shape = primitive::Cylinder{r, h};
        }
        else if (shape == "Cone")
        {
            p.shape = primitive::Cone{r, h};
        }
        else
        {
            p.shape = primitive::Capsule{r, h};
        }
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
            {
                throw std::invalid_argument(std::string(key) + " requires an integer in 1..512");
            }
            return v.get<unsigned>();
        };
        p.shape = primitive::Grid{number("width"), number("depth"), count("xDivisions"), count("zDivisions")};
    }
    else
    {
        throw std::invalid_argument("unknown primitive shape: " + shape);
    }
    return p;
}

Json EncodePrimitive(const PrimitiveDesc& p, const auto& xyz)
{
    nlohmann::json item = {{"color", xyz(p.color)}};
    item["mode"] = p.mode == PrimitiveDrawMode::Wire ? "Wire" :
                   p.mode == PrimitiveDrawMode::Unlit ? "Unlit" : "Lit";
    std::visit([&](const auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            item["shape"] = "Box";
            item["size"] = xyz(shape.size);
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
            else
            {
                item["shape"] = "Plane";
            }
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
            if constexpr (std::is_same_v<T, primitive::Sphere>)
            {
                item["shape"] = "Sphere";
            }
            else
            {
                item["height"] = shape.height;
                if constexpr (std::is_same_v<T, primitive::Cylinder>)
                {
                    item["shape"] = "Cylinder";
                }
                else if constexpr (std::is_same_v<T, primitive::Cone>)
                {
                    item["shape"] = "Cone";
                }
                else
                {
                    item["shape"] = "Capsule";
                }
            }
        }
    }, p.shape);
    return item;
}

// オブジェクトの JSON を実行用の定義に変換し、種類ごとの設定とアセット参照を検証する。
ObjectDesc Decode(const Json& j)
{
    detail::CheckKeys(j, {"format", "id", "model", "texture", "primitive", "billboard", "rotation", "shadow", "toon", "useSceneRendering",
                          "outline", "scale", "offset", "simpleShadow", "collider", "sound", "particles", "lights", "interaction"});
    ObjectDesc o;
    Check(j.at("format") == "ToyKit.Object.1", "Unsupported object format");
    o.id = j.at("id").get<std::string>();
    o.useSceneRendering = j.value("useSceneRendering", false);
    Check(!o.useSceneRendering || (!j.contains("toon") && !j.contains("outline")), "Conflicting object rendering");
    auto number = [](const Json& value) {
        Check(value.is_number() && std::isfinite(value.get<float>()), "Expected finite number");
        return value.get<float>();
    };
    auto xyz = [&](const Json& v) {
        Check(v.is_array() && v.size() == 3, "Expected XYZ");
        return Vector3(number(v[0]), number(v[1]), number(v[2]));
    };
    Check(j.contains("model") + j.contains("texture") + j.contains("primitive") == 1, "Expected one object source");
    if (j.contains("texture"))
    {
        o.texture = j.at("texture").get<std::string>();
        const auto& board = j.at("billboard");
        detail::CheckKeys(board, {"facing", "pivot", "shading", "fog", "alphaMask"});
        const auto& facing = board.at("facing");
        if (facing == "CameraFacing")
        {
            o.facing = BillboardFacing::CameraFacing;
        }
        else if (facing == "ScreenAligned")
        {
            o.facing = BillboardFacing::ScreenAligned;
        }
        else
        {
            Check(facing == "YAxis", "Invalid billboard facing");
        }
        const auto& pivot = board.at("pivot");
        if (pivot == "Center")
        {
            o.pivot = BillboardPivot::Center;
        }
        else
        {
            Check(pivot == "BottomCenter", "Invalid billboard pivot");
        }
        const auto& shading = board.at("shading");
        if (shading == "Unlit")
        {
            o.shading = BillboardShading::Unlit;
        }
        else
        {
            Check(shading == "SimpleLit", "Invalid billboard shading");
        }
        o.fog = board.at("fog").get<bool>();
        o.alphaMask = board.at("alphaMask").get<bool>();
    }
    else
    {
        Check(!j.contains("billboard"), "Billboard requires texture");
        if (j.contains("primitive"))
        {
            o.primitive = ReadPrimitive(j.at("primitive"), xyz, number);
        }
        else
        {
            o.model = j.at("model").get<std::string>();
        }
        o.rotation = xyz(j.at("rotation"));
        o.shadow = j.at("shadow").get<bool>();
        if (!o.useSceneRendering)
        {
            o.toon = j.at("toon").get<bool>();
            const auto& line = j.at("outline");
            detail::CheckKeys(line, {"factor", "start", "end", "cycleSec"});
            o.outline.factor = number(line.at("factor"));
            o.outline.start = xyz(line.at("start"));
            o.outline.end = xyz(line.at("end"));
            o.outline.cycleSec = number(line.at("cycleSec"));
        }
    }
    o.scale = number(j.at("scale"));
    o.offset = xyz(j.at("offset"));

    const auto& shadow = j.at("simpleShadow");
    detail::CheckKeys(shadow, {"enabled", "mode", "maxStretch", "scale", "alpha"});
    o.simpleShadow = shadow.at("enabled").get<bool>();
    const auto& mode = shadow.at("mode");
    Check(mode == "Contact" || mode == "Directional", "Invalid simple shadow mode");
    if (mode == "Directional")
    {
        o.shadowMode = SimpleShadowMode::Directional;
    }
    o.maxStretch = number(shadow.at("maxStretch"));
    o.shadowScale = number(shadow.at("scale"));
    o.shadowAlpha = number(shadow.at("alpha"));

    const auto& box = j.at("collider");
    detail::CheckKeys(box, {"wall", "ground", "ceiling", "gravity", "offset", "scale"});
    o.wall = box.at("wall").get<bool>();
    o.ground = box.at("ground").get<bool>();
    o.ceiling = box.at("ceiling").get<bool>();
    o.gravity = box.at("gravity").get<bool>();
    o.boxOffset = xyz(box.at("offset"));
    o.boxScale = xyz(box.at("scale"));
    const auto& sound = j.at("sound");
    detail::CheckKeys(sound, {"file", "loop", "volume"});
    o.sound = sound.at("file").get<std::string>();
    o.loop = sound.at("loop").get<bool>();
    o.volume = number(sound.at("volume"));
    j.at("particles").get_to(o.particles);
    if (j.contains("interaction"))
    {
        o.interaction = detail::ReadInteraction(j.at("interaction"));
    }
    if (j.contains("lights"))
    {
        j.at("lights").get_to(o.lights);
    }
    o.Validate();
    return o;
}
} // namespace

ObjectDesc ParseObject(const std::string& json)
{
    return Decode(Json::parse(json));
}

ObjectAsset ResolveObject(const std::map<std::string, ParticleEffectDesc>& catalog, ObjectDesc desc)
{
    desc.Validate();
    ObjectAsset asset{std::move(desc), {}};
    for (const auto& ref : asset.desc.particles)
    {
        if (asset.particles.contains(ref.type))
        {
            continue;
        }
        const auto it = catalog.find(ref.type);
        if (it == catalog.end())
        {
            throw std::runtime_error("Missing object particle: " + ref.type);
        }
        asset.particles.emplace(ref.type, it->second);
    }
    return asset;
}

static Json Encode(const ObjectDesc& o)
{
    o.Validate();
    auto xyz = [](Vector3 v) { return Json::array({v.x, v.y, v.z}); };
    Json result{
        {"format","ToyKit.Object.1"}, {"id",o.id}, {"scale",o.scale},
        {"offset",xyz(o.offset)},
        {"collider", {{"wall",o.wall}, {"ground",o.ground}, {"ceiling",o.ceiling}, {"gravity",o.gravity},
                      {"offset",xyz(o.boxOffset)}, {"scale",xyz(o.boxScale)}}},
        {"sound", {{"file",o.sound}, {"loop",o.loop}, {"volume",o.volume}}},
        {"particles",o.particles}
    };
    if (o.interaction)
    {
        result["interaction"] = detail::WriteInteraction(*o.interaction);
    }
    if (!o.lights.empty())
    {
        result["lights"] = o.lights;
    }
    const bool directional = o.shadowMode == SimpleShadowMode::Directional;
    result["simpleShadow"] = {{"enabled", o.simpleShadow}, {"scale", o.shadowScale}, {"alpha", o.shadowAlpha},
                              {"mode", directional ? "Directional" : "Contact"}, {"maxStretch", o.maxStretch}};
    if (o.IsBillboard())
    {
        result["texture"] = o.texture;
        result["billboard"] = {
            {"facing", o.facing == BillboardFacing::CameraFacing ? "CameraFacing" :
                       o.facing == BillboardFacing::ScreenAligned ? "ScreenAligned" : "YAxis"},
            {"pivot", o.pivot == BillboardPivot::Center ? "Center" : "BottomCenter"},
            {"shading", o.shading == BillboardShading::Unlit ? "Unlit" : "SimpleLit"},
            {"fog", o.fog}, {"alphaMask", o.alphaMask}
        };
    }
    else
    {
        if (o.primitive)
        {
            result["primitive"] = EncodePrimitive(*o.primitive, xyz);
        }
        else
        {
            result["model"] = o.model;
        }
        result["rotation"] = xyz(o.rotation);
        result["shadow"] = o.shadow;
        if (o.useSceneRendering)
        {
            result["useSceneRendering"] = true;
        }
        else
        {
            result["toon"] = o.toon;
            result["outline"] = {{"factor",o.outline.factor}, {"start",xyz(o.outline.start)},
                                 {"end",xyz(o.outline.end)}, {"cycleSec",o.outline.cycleSec}};
        }
    }
    return result;
}

std::string ObjectJson(const ObjectDesc& o)
{
    return Encode(o).dump(2);
}

ObjectDesc ReadObject(const std::filesystem::path& file)
{
    std::ifstream in(file);
    auto o = Decode(Json::parse(in));
    Check(file.stem() == o.id, "Object ID must match filename");
    return o;
}

//=============================================================================
// 配置物の保存
//  original が空なら新規作成する。更新時はディスク上の定義と読み込み時の内容を照合し、
//  外部で変更されていなければバックアップを取って置き換える。
//=============================================================================
static void ValidateReferences(const DefinitionPaths& paths, const ObjectDesc& object)
{
    if (object.interaction && object.interaction->IsCollect())
    {
        ReadItem(paths, object.interaction->itemId);
    }
}

ObjectDesc ReadProjectObject(const DefinitionPaths& paths, const std::filesystem::path& file)
{
    auto object = ReadObject(file);
    ValidateReferences(paths, object);
    return object;
}

void SaveObject(const DefinitionPaths& paths, const std::filesystem::path& file, const ObjectDesc& object, const ObjectDesc* original)
{
    paths.RequireJsonFile(DefinitionPaths::Objects, file, object.id);
    ValidateReferences(paths, object);
    auto data = Encode(object);
    detail::SaveDefinition(file, data, original, ReadObject, [](const auto& value) {
        return Encode(value);
    });
}

} // namespace toy::kit
