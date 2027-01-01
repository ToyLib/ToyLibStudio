#include "../../ProjectDefaultsCodec.h"
#include "../../JsonDocument.h"
#include "KitScene/Audio/SceneAudioDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../../JsonKeys.h"
#include "Utils/Log.h"
#include <fstream>
#include <stdexcept>

namespace toy::kit {

using Json = nlohmann::json;

SceneAudioDesc detail::DecodeSceneAudio(const Json& bgm)
{
    detail::CheckKeys(bgm, {"mode", "file", "volume", "fadeInSec"});
    SceneAudioDesc desc;
    if (bgm.contains("mode"))
    {
        const auto mode = bgm.at("mode").get<std::string>();
        const auto it = std::find(std::begin(BGMModeNames), std::end(BGMModeNames), mode);
        if (it == std::end(BGMModeNames))
        {
            throw std::invalid_argument("Unknown BGM mode: " + mode);
        }
        desc.mode = static_cast<BGMMode>(it - std::begin(BGMModeNames));
    }
    desc.file = bgm.value("file", desc.file);
    auto readNumber = [&](const char* key, float& value) {
        if (const auto field = bgm.find(key); field != bgm.end())
        {
            if (!field->is_number())
            {
                throw std::invalid_argument(std::string(key) + " must be a number");
            }
            field->get_to(value);
        }
    };
    readNumber("volume", desc.volume);
    readNumber("fadeInSec", desc.fadeInSec);
    if (!desc.Valid())
    {
        throw std::invalid_argument("Invalid scene audio settings");
    }
    return desc;
}

Json detail::EncodeSceneAudio(const SceneAudioDesc& desc, bool includeDefaults)
{
    if (!desc.Valid())
    {
        throw std::invalid_argument("Invalid scene audio settings");
    }
    // モードを切り替えても選択済みの曲と調整値を復元できるようにする。
    const SceneAudioDesc defaults;
    Json bgm = Json::object();
    if (includeDefaults || desc.mode != defaults.mode)
    {
        bgm["mode"] = BGMModeNames[static_cast<size_t>(desc.mode)];
    }
    if (includeDefaults || !desc.file.empty())
    {
        bgm["file"] = desc.file;
    }
    if (includeDefaults || desc.volume != defaults.volume)
    {
        bgm["volume"] = desc.volume;
    }
    if (includeDefaults || desc.fadeInSec != defaults.fadeInSec)
    {
        bgm["fadeInSec"] = desc.fadeInSec;
    }
    return bgm;
}

SceneAudioDesc ParseSceneAudio(const std::string& json)
{
    return detail::DecodeSceneAudio(Json::parse(json));
}

std::string SceneAudioJson(const SceneAudioDesc& desc)
{
    return detail::EncodeSceneAudio(desc).dump(2) + "\n";
}

bool SceneAudioDocument::Reload(const DefinitionPaths& paths)
{
    if (!paths.IsSceneDestination(mPath, DefinitionPaths::SceneFile::Audio))
    {
        return false;
    }
    try
    {
        std::ifstream input(mPath);
        if (!input)
        {
            return false;
        }
        const auto root = Json::parse(input);
        const auto next = detail::DecodeSceneAudio(root);
        mSettings = next;
        mSource = root.dump();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene audio %s: %s", mPath.c_str(), e.what());
        return false;
    }
}

bool SceneAudioDocument::SaveAs(const DefinitionPaths& paths, const std::string& path, const SceneAudioDesc& settings)
{
    return paths.IsSceneDestination(path, DefinitionPaths::SceneFile::Audio) && settings.Valid() && detail::SaveJson(path, detail::EncodeSceneAudio(settings));
}

bool SceneAudioDocument::Save(const DefinitionPaths& paths, const SceneAudioDesc& settings)
{
    if (!paths.IsSceneDestination(mPath, DefinitionPaths::SceneFile::Audio) || !settings.Valid())
    {
        return false;
    }
    const auto root = detail::EncodeSceneAudio(settings);
    if (!detail::SaveJson(mPath, root, mSource))
    {
        return false;
    }
    mSettings = settings;
    mSource = root.dump();
    return true;
}

SceneAudioDocument LoadSceneAudio(const DefinitionPaths& paths, const std::string& id)
{
    const auto file = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Audio));
    SceneAudioDocument document(file.string());
    std::error_code ec;
    if (!file.empty() && std::filesystem::exists(file, ec) && !document.Reload(paths))
    {
        toy::LogError("Failed to load scene audio: %s", file.string().c_str());
    }
    return document;
}

} // namespace toy::kit
