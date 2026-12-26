#include "KitScene/SceneAudio.h"
#include "KitCore/DefinitionPaths.h"
#include "Audio/AudioSystem.h"
#include "Utils/Log.h"
#include <stdexcept>
#include <utility>

namespace toy::kit {

// 保存済みの BGM/... と 定義データ/BGM/... を API 境界で分ける。
bool SceneAudio::Play(AudioSystem& audio, MusicLayer layer, const SceneAudioDesc& settings)
{
    if (settings.mode != BGMMode::Play || !settings.Valid())
    {
        return false;
    }
    const auto& file = settings.file;
    const bool studio = file.starts_with(DefinitionPaths::Prefix(DefinitionPaths::BGM));
    const auto path = studio ? file.substr(file.find('/') + 1) : file;
    return audio.PlayMusic(layer, studio ? Mount::Definitions : Mount::Assets, path,
                            {.volume = settings.volume, .fadeInSec = settings.fadeInSec});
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

void SceneAudio::Apply(AudioSystem* system, SceneAudioDesc settings)
{
    if (!settings.Valid()) throw std::invalid_argument("Invalid scene audio settings");
    mAudioSystem = system;
    mSettings = std::move(settings);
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
        if (!Play(audioSystem, MusicLayer::Scene, bgm))
        {
            audioSystem.StopMusic(toy::MusicLayer::Scene);
            toy::LogError("BGM unavailable: %s", bgm.file.c_str());
        }
        break;
    }
}

} // namespace toy::kit
