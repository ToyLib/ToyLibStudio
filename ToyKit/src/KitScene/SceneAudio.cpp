#include "../ProjectDefaultsJson.h"
#include "../JsonDocument.h"
#include "KitScene/SceneAudio.h"
#include "../JsonKeys.h"
#include "KitStudio/StudioPaths.h"
#include "Audio/AudioSystem.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace toy::kit {
bool SceneAudioDesc::Valid() const
{
    const auto& bgm = *this;
    if (!std::isfinite(bgm.volume) || bgm.volume < 0 || bgm.volume > 1 ||
        !std::isfinite(bgm.fadeInSec) || bgm.fadeInSec < 0 ||
        static_cast<size_t>(bgm.mode) >= std::size(BGMModeNames))
    {
        return false;
    }
    if (bgm.file.empty())
    {
        return bgm.mode != BGMMode::Play;
    }
    const std::filesystem::path path(bgm.file);
    return (bgm.file.starts_with(std::string(StudioPaths::BGM) + "/") ||
               bgm.file.starts_with(StudioPaths::Prefix(StudioPaths::BGM))) &&
           path.has_filename() && path.lexically_normal().generic_string() == bgm.file &&
           bgm.file.find('\\') == std::string::npos;
}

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

// 保存済みの BGM/... と Studio/BGM/... を API 境界で分ける。
bool SceneAudioDesc::Play(AudioSystem& audio, MusicLayer layer) const
{
    if (mode != BGMMode::Play || !Valid())
    {
        return false;
    }
    const bool studio = file.starts_with(StudioPaths::Prefix(StudioPaths::BGM));
    const auto path = studio ? file.substr(file.find('/') + 1) : file;
    return audio.PlayMusic(layer, studio ? Mount::Studio : Mount::Assets, path,
                            {.volume = volume, .fadeInSec = fadeInSec});
}

void SceneAudio::InitFromCode(AudioSystem* audioSystem, SceneAudioDesc settings)
{
    if (mCodeDefined || !mPath.empty())
    {
        throw std::logic_error("Scene audio is already initialized");
    }
    if (!settings.Valid())
    {
        throw std::invalid_argument("Invalid scene audio settings");
    }
    mAudioSystem = audioSystem;
    mCodeDefined = true;
    mSettings = std::move(settings);
    Apply();
}

void SceneAudio::Init(AudioSystem* audioSystem, const std::string& path)
{
    mAudioSystem = audioSystem;
    mCodeDefined = false;
    mPath = path;
    std::error_code ec;
    if (!path.empty() && std::filesystem::exists(path, ec) && !Reload())
    {
        toy::LogError("Failed to load scene audio: %s", path.c_str());
    }
}

void SceneAudio::Release()
{
    if (mAudioSystem)
    {
        mAudioSystem->StopMusic(toy::MusicLayer::Preview);
        mAudioSystem->StopMusic(toy::MusicLayer::Override);
    }
    *this = {};
}

bool SceneAudio::Reload()
{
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
        Apply();
        return true;
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene audio %s: %s", mPath.c_str(), e.what());
        return false;
    }
}

bool SceneAudio::SaveAs(const std::string& path, const SceneAudioDesc& settings)
{
    return !path.empty() && settings.Valid() && JsonHelper::CreateNewFile(path, detail::EncodeSceneAudio(settings));
}

bool SceneAudio::Save(const SceneAudioDesc& settings)
{
    if (mPath.empty() || !settings.Valid())
    {
        return false;
    }
    const auto root = detail::EncodeSceneAudio(settings);
    if (mSource.empty())
    {
        if (!JsonHelper::CreateNewFile(mPath, root))
        {
            return false;
        }
    }
    else if (!detail::ReplaceJsonIfUnchanged(mPath, mSource, root))
    {
        return false;
    }
    mSettings = settings;
    mSource = root.dump();
    Apply();
    return true;
}

void SceneAudio::Apply()
{
    if (!mAudioSystem)
    {
        return;
    }
    auto& audioSystem = *mAudioSystem;
    audioSystem.StopMusic(toy::MusicLayer::Preview);
    const auto& bgm = mSettings;
    switch (bgm.mode)
    {
    case BGMMode::Continue:
        break;
    case BGMMode::Stop:
        audioSystem.StopMusic(toy::MusicLayer::Scene);
        break;
    case BGMMode::Play:
        if (!bgm.Play(audioSystem, MusicLayer::Scene))
        {
            audioSystem.StopMusic(toy::MusicLayer::Scene);
            toy::LogError("BGM unavailable: %s", bgm.file.c_str());
        }
        break;
    }
}

} // namespace toy::kit
