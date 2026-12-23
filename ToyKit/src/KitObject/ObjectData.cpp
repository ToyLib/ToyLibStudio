#include "KitParticle/ParticleJson.h"
#include "KitObject/ObjectData.h"
#include "KitLight/LocalLightJson.h"
#include "KitStudio/GearPaths.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Utils/JsonHelper.h"
#include "../JsonKeys.h"
#include "../KitScene/SceneLayoutValidation.h"
#include <fstream>
#include <cmath>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;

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
    if (item.contains("color")) p.color = xyz(item.at("color"));
    const auto mode = item.value("mode", std::string("Lit"));
    if (mode == "Wire") p.mode = PrimitiveDrawMode::Wire;
    else if (mode == "Unlit") p.mode = PrimitiveDrawMode::Unlit;
    else if (mode != "Lit") throw std::invalid_argument("mode must be Lit, Unlit or Wire");

    const auto shape = item.at("shape").get<std::string>();
    auto dimensions = item;
    for (const auto* key : {"shape", "color", "mode"})
        dimensions.erase(key);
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
    detail::ValidatePrimitive(p, Vector3::Zero, Quaternion::Identity, 1.f);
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

// オブジェクトの JSON を実行用の定義に変換し、種類ごとの設定とアセット参照を検証する。
ObjectData Decode(const Json& j)
{
    detail::CheckKeys(j, {"format", "id", "model", "texture", "primitive", "billboard", "rotation", "shadow", "toon",
                          "outline", "scale", "offset", "simpleShadow", "collider", "sound", "particles", "lights"});
    ObjectData o;
    Check(j.at("format") == "ToyKit.Object.1", "Unsupported object format");
    o.id = j.at("id").get<std::string>();
    Check(GearPaths::ValidId(o.id), "Invalid object ID");
    auto inFolder = [](const std::string& file, const char* folder) {
        return file.starts_with(GearPaths::Prefix(folder)) ||
               file.starts_with(std::string(GearPaths::Standard) + "/" + folder + "/");
    };
    auto asset = [&](const std::string& file, const char* folder) {
        const fs::path path(file);
        Check(inFolder(file, folder) && path.has_filename() && path.lexically_normal() == path &&
              file.find_first_of("\\:") == std::string::npos && file.find('\0') == std::string::npos, folder);
    };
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
        asset(o.texture, GearPaths::Textures);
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
            o.pivot = BillboardComponent::Pivot::Center;
        }
        else
        {
            Check(pivot == "BottomCenter", "Invalid billboard pivot");
        }
        const auto& shading = board.at("shading");
        if (shading == "Unlit")
        {
            o.shading = BillboardComponent::Shading::Unlit;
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
            asset(o.model, inFolder(o.model, GearPaths::Models) ? GearPaths::Models : GearPaths::Objects);
        }
        o.rotation = xyz(j.at("rotation"));
        o.shadow = j.at("shadow").get<bool>();
        o.toon = j.at("toon").get<bool>();
        const auto& line = j.at("outline");
        detail::CheckKeys(line, {"factor", "start", "end", "cycleSec"});
        o.outline.factor = number(line.at("factor"));
        o.outline.start = xyz(line.at("start"));
        o.outline.end = xyz(line.at("end"));
        o.outline.cycleSec = number(line.at("cycleSec"));
        Check(o.outline.factor >= 1 && o.outline.cycleSec >= 0, "Invalid outline");
    }
    o.scale = number(j.at("scale"));
    Check(o.scale > 0, "Invalid scale");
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
    Check(o.maxStretch >= 1.f && o.maxStretch <= 8.f, "Invalid maximum shadow stretch");
    o.shadowScale = number(shadow.at("scale"));
    o.shadowAlpha = number(shadow.at("alpha"));
    Check(o.shadowScale > 0 && o.shadowAlpha >= 0 && o.shadowAlpha <= 1, "Invalid simple shadow");

    const auto& box = j.at("collider");
    detail::CheckKeys(box, {"wall", "ground", "ceiling", "gravity", "offset", "scale"});
    o.wall = box.at("wall").get<bool>();
    o.ground = box.at("ground").get<bool>();
    o.ceiling = box.at("ceiling").get<bool>();
    o.gravity = box.at("gravity").get<bool>();
    o.boxOffset = xyz(box.at("offset"));
    o.boxScale = xyz(box.at("scale"));
    Check(o.boxScale.x > 0 && o.boxScale.y > 0 && o.boxScale.z > 0, "Invalid collider scale");
    const auto& sound = j.at("sound");
    detail::CheckKeys(sound, {"file", "loop", "volume"});
    o.sound = sound.at("file").get<std::string>();
    if (!o.sound.empty())
    {
        asset(o.sound, GearPaths::SE);
    }
    o.loop = sound.at("loop").get<bool>();
    o.volume = number(sound.at("volume"));
    Check(o.volume >= 0 && o.volume <= 1, "Invalid volume");
    j.at("particles").get_to(o.particles);
    if (j.contains("lights")) j.at("lights").get_to(o.lights);
    return o;
}
} // namespace

std::string ObjectJson(const ObjectData& o)
{
    auto xyz = [](Vector3 v) { return Json::array({v.x, v.y, v.z}); };
    Json result{
        {"format","ToyKit.Object.1"}, {"id",o.id}, {"scale",o.scale},
        {"offset",xyz(o.offset)},
        {"collider", {{"wall",o.wall}, {"ground",o.ground}, {"ceiling",o.ceiling}, {"gravity",o.gravity},
                      {"offset",xyz(o.boxOffset)}, {"scale",xyz(o.boxScale)}}},
        {"sound", {{"file",o.sound}, {"loop",o.loop}, {"volume",o.volume}}},
        {"particles",o.particles}
    };
    if (!o.lights.empty()) result["lights"] = o.lights;
    const bool directional = o.shadowMode == SimpleShadowMode::Directional;
    result["simpleShadow"] = {{"enabled", o.simpleShadow}, {"scale", o.shadowScale}, {"alpha", o.shadowAlpha},
                              {"mode", directional ? "Directional" : "Contact"}, {"maxStretch", o.maxStretch}};
    if (o.IsBillboard())
    {
        Check(o.model.empty() && !o.primitive, "Expected only texture");
        result["texture"] = o.texture;
        result["billboard"] = {
            {"facing", o.facing == BillboardFacing::CameraFacing ? "CameraFacing" :
                       o.facing == BillboardFacing::ScreenAligned ? "ScreenAligned" : "YAxis"},
            {"pivot", o.pivot == BillboardComponent::Pivot::Center ? "Center" : "BottomCenter"},
            {"shading", o.shading == BillboardComponent::Shading::Unlit ? "Unlit" : "SimpleLit"},
            {"fog", o.fog}, {"alphaMask", o.alphaMask}
        };
    }
    else
    {
        if (o.primitive)
        {
            Check(o.model.empty(), "Expected only primitive");
            result["primitive"] = EncodePrimitive(*o.primitive, xyz);
        }
        else result["model"] = o.model;
        result["rotation"] = xyz(o.rotation);
        result["toon"] = o.toon;
        result["shadow"] = o.shadow;
        result["outline"] = {{"factor",o.outline.factor}, {"start",xyz(o.outline.start)},
                             {"end",xyz(o.outline.end)}, {"cycleSec",o.outline.cycleSec}};
    }
    return result.dump(2);
}

ObjectData ReadObject(const std::filesystem::path& file)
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
void SaveObject(const std::filesystem::path& file, const ObjectData& object, const std::string& original)
{
    auto data = Json::parse(ObjectJson(object));
    Check(Decode(data).id == file.stem(), "Object ID must match filename");
    if (original.empty())
    {
        Check(JsonHelper::CreateNewFile(file, data), "Cannot create file. Check ID and permissions.");
    }
    else
    {
        Check(original == ObjectJson(ReadObject(file)), "File changed on disk. Reload or Save As.");
        Check(JsonHelper::ReplaceWithBackup(file, data), "Backup or save failed.");
    }
}

Cube ObjectData::PrimitiveBounds() const
{
    const Vector3 half = std::visit([](const auto& shape) -> Vector3 {
        using T = std::decay_t<decltype(shape)>;
        // 水平な面には上面を Y=0 に保ったまま判定用の厚みを持たせる。
        if constexpr (std::is_same_v<T, primitive::Box>) return shape.size * .5f;
        else if constexpr (requires { shape.width; }) return Vector3{shape.width*.5f, 0, shape.depth*.5f};
        else if constexpr (std::is_same_v<T, primitive::Ring>) return Vector3{shape.outerRadius, 0, shape.outerRadius};
        else if constexpr (std::is_same_v<T, primitive::Sphere>) return Vector3::One * shape.radius;
        else return Vector3{shape.radius, shape.height*.5f, shape.radius};
    }, primitive.value().shape);
    return {Vector3{-half.x, half.y == 0 ? -.01f : -half.y, -half.z}, half};
}

Cube ObjectData::BillboardBounds(int width, int height) const
{
    // カメラに追従しない判定箱。奥行きは幅を基準に Box scale で調整する。
    const float half = width * .5f;
    const float bottom = pivot == BillboardComponent::Pivot::Center ? -height * .5f : 0.f;
    return {Vector3(-half, bottom, -half), Vector3(half, bottom + height, half)};
}

Cube ObjectData::Bounds(Cube mesh) const
{
    // 寸法を変更しても箱の中心は移動させない。
    const auto center = (mesh.min + mesh.max) * .5f;
    mesh.min = mesh.min - center;
    mesh.max = mesh.max - center;
    return BoundingVolumeComponent::AdjustedBounds(mesh, center + offset + boxOffset, boxScale);
}

} // namespace toy::kit
