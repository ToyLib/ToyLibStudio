#include "KitWorld/Capture/SceneCaptureJson.h"
#include <algorithm>
#include <array>
#include <limits>
#include "../../JsonDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>
#include "../../JsonKeys.h"

namespace toy::kit {
std::set<std::string> ListCaptureIds(const DefinitionPaths& paths)
{
    namespace fs = std::filesystem;
    std::set<std::string> options;
    for (const auto& dir : {paths.Directory(DefinitionPaths::Captures),
                            paths.Resolve(DefinitionPaths::StandardTemplates(DefinitionPaths::Captures))})
    {
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            const auto& path = it->path();
            const auto id = path.stem().string();
            if (!it->is_symlink(ec) && it->is_regular_file(ec) && path.extension() == ".json" && DefinitionPaths::ValidId(id))
            {
                options.insert(id);
            }
        }
    }
    return options;
}

namespace {
using Json = nlohmann::json;
constexpr std::array modes{"Fixed", "Mirror", "Water"};
constexpr std::array materials{"Plain", "Monitor", "Mirror", "Water"};

int Index(const auto& names, const Json& value)
{
    auto it = std::find(names.begin(), names.end(), value.get<std::string>());
    if (it == names.end())
    {
        throw std::invalid_argument("Unknown capture or surface mode");
    }
    return int(it - names.begin());
}

SceneCaptureDesc Decode(const Json& j)
{
    detail::CheckKeys(j, {"format", "id", "capture", "surface", "attachment"});
    SceneCaptureDesc d;
    d.id = j.at("id");
    if (j.at("format") != "ToyKit.SceneCapture.1")
    {
        throw std::invalid_argument("Unsupported SceneCapture format");
    }
    auto& c = j.at("capture");
    detail::CheckKeys(c, {"mode", "width", "height", "updateHz", "fov", "surfaceWidth", "surfaceHeight"});
    d.mode = CaptureMode(Index(modes, c.at("mode")));
    auto pixels = [](const Json& value) {
        if (!value.is_number_integer() || value < 0 || value > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument("Expected integer capture dimension");
        }
        return value.get<int>();
    };
    d.camera.width = pixels(c.at("width"));
    d.camera.height = pixels(c.at("height"));
    d.camera.fov = c.at("fov");
    d.camera.updateHz = c.at("updateHz");
    d.area.scWidth = c.at("surfaceWidth");
    d.area.scHeight = c.at("surfaceHeight");
    if (j.contains("attachment"))
    {
        const auto& a = j.at("attachment");
        detail::CheckKeys(a, {"mode", "position", "rotation", "bone", "followPosition", "followRotation",
                              "followScale", "hideTarget"});
        auto& m = d.attachment;
        m.mode = CaptureMount(Index(std::to_array(CaptureMountNames), a.at("mode")));
        auto vector = [](const Json& v) {
            if (!v.is_array() || v.size() != 3)
            {
                throw std::invalid_argument("Expected three coordinates");
            }
            return Vector3(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
        };
        m.position = vector(a.at("position"));
        m.rotation = vector(a.at("rotation"));
        m.bone = a.at("bone");
        m.followPosition = a.at("followPosition");
        m.followRotation = a.at("followRotation");
        m.followScale = a.at("followScale");
        m.hideTarget = a.at("hideTarget");
    }
    auto& s = j.at("surface");
    detail::CheckKeys(s, {"enabled", "mode", "width", "height", "opacity", "flipX", "flipY", "tint",
                          "scanlineStrength"});
    d.surface = s.at("enabled");
    d.material = SurfaceMode(Index(materials, s.at("mode")));
    d.width = s.at("width");
    d.height = s.at("height");
    d.opacity = s.at("opacity");
    d.flipX = s.at("flipX");
    d.flipY = s.at("flipY");
    d.scanlineStrength = s.at("scanlineStrength");
    const auto& rgb = s.at("tint");
    if (!rgb.is_array() || rgb.size() != 3)
    {
        throw std::invalid_argument("Expected RGB tint");
    }
    d.tint = Vector3(rgb[0].get<float>(), rgb[1].get<float>(), rgb[2].get<float>());
    d.Validate();
    return d;
}
}

SceneCaptureDesc ParseCapture(const std::string& json)
{
    return Decode(Json::parse(json));
}

SceneCaptureDesc LoadCapture(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid capture ID: " + id);
    }
    auto file = paths.Source(DefinitionPaths::Capture(id));
    if (!std::filesystem::exists(file))
    {
        file = paths.Source(DefinitionPaths::StandardCapture(id));
    }
    if (!std::filesystem::exists(file))
    {
        throw std::runtime_error("Missing capture preset: " + id);
    }
    return ReadCapture(file);
}

std::string CaptureJson(const SceneCaptureDesc& d)
{
    d.Validate();
    Json j = {{"format","ToyKit.SceneCapture.1"}, {"id",d.id},
        {"capture", {{"mode",modes.at(int(d.mode))}, {"width",d.camera.width}, {"height",d.camera.height},
            {"updateHz",d.camera.updateHz}, {"fov",d.camera.fov},
            {"surfaceWidth",d.area.scWidth}, {"surfaceHeight",d.area.scHeight}}},
        {"surface", {{"enabled",d.surface}, {"mode",materials.at(int(d.material))},
            {"width",d.width}, {"height",d.height}, {"opacity",d.opacity},
            {"flipX",d.flipX}, {"flipY",d.flipY}}}};
    j["surface"]["tint"] = {d.tint.x, d.tint.y, d.tint.z};
    j["surface"]["scanlineStrength"] = d.scanlineStrength;
    const auto& m = d.attachment;
    if (m.mode != CaptureMount::World)
    {
        j["attachment"] = {{"mode", std::to_array(CaptureMountNames).at(int(m.mode))}, {"bone", m.bone},
            {"position", {m.position.x, m.position.y, m.position.z}},
            {"rotation", {m.rotation.x, m.rotation.y, m.rotation.z}},
            {"followPosition", m.followPosition}, {"followRotation", m.followRotation},
            {"followScale", m.followScale}, {"hideTarget", m.hideTarget}};
    }
    return j.dump(2);
}

SceneCaptureDesc ReadCapture(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    auto d = Decode(Json::parse(stream));
    if (file.stem() != d.id)
    {
        throw std::invalid_argument("Capture ID must match filename");
    }
    return d;
}

void SaveCapture(const DefinitionPaths& paths, const std::filesystem::path& file, const SceneCaptureDesc& data, const SceneCaptureDesc* original)
{
    paths.RequireJsonFile(DefinitionPaths::Captures, file, data.id);
    auto j = Json::parse(CaptureJson(data));
    detail::SaveDefinition(file, j, original, ReadCapture, [](const auto& value) {
        return Json::parse(CaptureJson(value));
    });
}

} // namespace toy::kit
