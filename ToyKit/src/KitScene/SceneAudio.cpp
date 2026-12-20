#include "KitScene/SceneAudio.h"
#include "KitStudio/StudioPaths.h"
#include "Audio/AudioSystem.h"
#include "Utils/JsonHelper.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace toy::kit {
namespace {
using Json = nlohmann::json;

bool Valid(const SceneAudioSettings& bgm)
{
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

Json Encode(const SceneAudioSettings& bgm)
{
    return {{"bgm", {{"mode", BGMModeNames[static_cast<int>(bgm.mode)]}, {"file", bgm.file},
                     {"volume", bgm.volume}, {"fadeInSec", bgm.fadeInSec}}}};
}
} // namespace

// 保存済みの BGM/... と Studio/BGM/... を API 境界で分ける。
bool SceneAudioSettings::Play(AudioSystem& audio, MusicLayer layer) const
{
    const bool studio = file.starts_with(StudioPaths::Prefix(StudioPaths::BGM));
    const auto path = studio ? file.substr(file.find('/') + 1) : file;
    return !path.empty() && audio.PlayMusic(layer, studio ? Mount::Studio : Mount::Assets, path,
                                             {.volume = volume, .fadeInSec = fadeInSec});
}

void SceneAudio::InitFromCode(AudioSystem* audioSystem, SceneAudioSettings settings)
{
    if (mCodeDefined || !mPath.empty())
    {
        throw std::logic_error("Scene audio is already initialized");
    }
    if (!Valid(settings))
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
        const auto& b = root.at("bgm");
        const auto mode = b.at("mode").get<std::string>();
        const auto it = std::find(std::begin(BGMModeNames), std::end(BGMModeNames), mode);
        if (it == std::end(BGMModeNames))
        {
            return false;
        }
        SceneAudioSettings next{static_cast<BGMMode>(it - std::begin(BGMModeNames)),
                                b.at("file").get<std::string>(), b.at("volume").get<float>(),
                                b.at("fadeInSec").get<float>()};
        if (!Valid(next))
        {
            return false;
        }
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

bool SceneAudio::SaveAs(const std::string& path, const SceneAudioSettings& settings)
{
    return !path.empty() && Valid(settings) && JsonHelper::CreateNewFile(path, Encode(settings));
}

bool SceneAudio::Save(const SceneAudioSettings& settings)
{
    if (mPath.empty() || !Valid(settings))
    {
        return false;
    }
    const auto root = Encode(settings);
    if (mSource.empty())
    {
        if (!JsonHelper::CreateNewFile(mPath, root))
        {
            return false;
        }
    }
    else
    {
        std::ifstream input(mPath);
        if (!input)
        {
            return false;
        }
        const auto current = Json::parse(input, nullptr, false);
        input.close();
        if (current.is_discarded() || current.dump() != mSource ||
            !JsonHelper::ReplaceWithBackup(mPath, root))
        {
            return false;
        }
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
