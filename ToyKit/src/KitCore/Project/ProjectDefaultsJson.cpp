#include "KitCore/Project/ProjectDefaultsJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../../JsonKeys.h"
#include "../../ProjectDefaultsCodec.h"
#include "../../KitScene/Environment/EnvironmentJson.h"
#include "../../KitScene/Layout/SceneLayoutJson.h"
#include <fstream>

namespace toy::kit {
namespace {
using Json = nlohmann::json;

ProjectDefaults Decode(const Json& root)
{
    detail::CheckKeys(root, {"character", "environment", "layout", "audio", "hud"});
    ProjectDefaults result;
    auto read = [&](const char* key, auto& desc, auto decode) {
        if (const auto it = root.find(key); it != root.end())
        {
            try
            {
                desc = decode(*it);
            }
            catch (const std::exception& e)
            {
                throw std::invalid_argument(std::string(key) + ": " + e.what());
            }
        }
    };
    read("character", result.character, character::DecodeCharacterDefaults);
    read("environment", result.environment, detail::DecodeEnvironment);
    read("layout", result.layout, detail::DecodeSceneLayout);
    read("audio", result.audio, detail::DecodeSceneAudio);
    read("hud", result.hud, detail::DecodeHudDefaults);
    return result;
}
} // namespace

ProjectDefaults ParseProjectDefaults(const std::string& json)
{
    return Decode(Json::parse(json));
}

ProjectDefaults LoadProjectDefaults(const DefinitionPaths& paths)
{
    if (paths.DataRoot().empty())
    {
        return {};
    }
    const auto file = paths.Source(DefinitionPaths::Defaults());
    if (!std::filesystem::exists(file))
    {
        return {};
    }
    try
    {
        std::ifstream input(file);
        if (!input)
        {
            throw std::runtime_error("Cannot open defaults file");
        }
        return Decode(Json::parse(input));
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(file.string() + ": " + e.what());
    }
}

std::string ProjectDefaultsJson(const ProjectDefaults& defaults)
{
    const Json data = {
        {"character", character::EncodeCharacterDefaults(defaults.character)},
        {"environment", detail::EncodeEnvironment(defaults.environment)},
        {"layout", detail::EncodeSceneLayout(defaults.layout)},
        {"audio", detail::EncodeSceneAudio(defaults.audio, true)},
        {"hud", detail::EncodeHudDefaults(defaults.hud)}
    };
    return data.dump(2) + "\n";
}

} // namespace toy::kit
