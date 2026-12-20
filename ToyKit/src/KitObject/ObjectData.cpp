#include "KitParticle/ParticleJson.h"
#include "KitObject/ObjectData.h"
#include "KitStudio/StudioPaths.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Utils/JsonHelper.h"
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

// オブジェクトの JSON を実行用の定義に変換し、種類ごとの設定とアセット参照を検証する。
ObjectData Decode(const Json& j)
{
    ObjectData o;
    Check(j.at("format") == "ToyKit.Object.1", "Unsupported object format");
    o.id = j.at("id").get<std::string>();
    Check(StudioPaths::ValidId(o.id), "Invalid object ID");
    auto inFolder = [](const std::string& file, const char* folder) {
        return file.starts_with(StudioPaths::Prefix(folder)) ||
               file.starts_with(std::string(StudioPaths::Standard) + "/" + folder + "/");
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
    Check(j.contains("model") != j.contains("texture"), "Specify either model or texture");
    if (j.contains("texture"))
    {
        o.texture = j.at("texture").get<std::string>();
        asset(o.texture, StudioPaths::Textures);
        const auto& board = j.at("billboard");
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
        o.model = j.at("model").get<std::string>();
        asset(o.model, inFolder(o.model, StudioPaths::Models) ? StudioPaths::Models : StudioPaths::Objects);
        o.rotation = xyz(j.at("rotation"));
        o.shadow = j.at("shadow").get<bool>();
        o.toon = j.at("toon").get<bool>();
        const auto& line = j.at("outline");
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
    o.wall = box.at("wall").get<bool>();
    o.ground = box.at("ground").get<bool>();
    o.ceiling = box.at("ceiling").get<bool>();
    o.gravity = box.at("gravity").get<bool>();
    o.boxOffset = xyz(box.at("offset"));
    o.boxScale = xyz(box.at("scale"));
    Check(o.boxScale.x > 0 && o.boxScale.y > 0 && o.boxScale.z > 0, "Invalid collider scale");
    const auto& sound = j.at("sound");
    o.sound = sound.at("file").get<std::string>();
    if (!o.sound.empty())
    {
        asset(o.sound, StudioPaths::SE);
    }
    o.loop = sound.at("loop").get<bool>();
    o.volume = number(sound.at("volume"));
    Check(o.volume >= 0 && o.volume <= 1, "Invalid volume");
    j.at("particles").get_to(o.particles);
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
    const bool directional = o.shadowMode == SimpleShadowMode::Directional;
    result["simpleShadow"] = {{"enabled", o.simpleShadow}, {"scale", o.shadowScale}, {"alpha", o.shadowAlpha},
                              {"mode", directional ? "Directional" : "Contact"}, {"maxStretch", o.maxStretch}};
    if (o.IsBillboard())
    {
        Check(o.model.empty(), "Specify either model or texture");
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
        result["model"] = o.model;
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
