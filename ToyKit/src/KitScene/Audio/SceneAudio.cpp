#include "KitScene/Audio/SceneAudio.h"
#include "Audio/AudioSystem.h"
#include "Utils/Log.h"
#include <stdexcept>
#include <utility>

namespace toy::kit {

bool SceneAudio::Play(AudioSystem& audio, MusicLayer layer, const SceneAudioDesc& settings)
{
    if (settings.mode != BGMMode::Play || !settings.Valid())
    {
        return false;
    }
    return audio.PlayLogicalMusic(layer, settings.file,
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
    if (!settings.Valid())
    {
        throw std::invalid_argument("Invalid scene audio settings");
    }
    mAudioSystem = system;
    mSettings = std::move(settings);
    if (!mPhaseBGM)
    {
        UpdateMusic();
    }
}

void SceneAudio::ApplyPhase(const std::optional<SceneAudioDesc>& bgm)
{
    if (!bgm && !mPhaseBGM)
    {
        return;
    }
    if (bgm && !bgm->Valid())
    {
        throw std::invalid_argument("Invalid phase audio settings");
    }
    mPhaseBGM = bgm;
    UpdateMusic();
}

void SceneAudio::UpdateMusic()
{
    if (!mAudioSystem)
    {
        return;
    }
    auto& audioSystem = *mAudioSystem;
    audioSystem.StopMusic(toy::MusicLayer::Preview);
    const auto& bgm = mPhaseBGM ? *mPhaseBGM : mSettings;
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
