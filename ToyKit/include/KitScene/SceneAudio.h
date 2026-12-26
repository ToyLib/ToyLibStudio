#pragma once
#include <optional>

#include "KitScene/SceneAudioDesc.h"

namespace toy { class AudioSystem; enum class MusicLayer; }

namespace toy::kit {

// 通常曲はシーンをまたいで継続できる。試聴と一時上書きはシーン終了時に止める。
class SceneAudio
{
public:
    static bool Play(AudioSystem& audio, MusicLayer layer, const SceneAudioDesc& settings);
    void Apply(AudioSystem* audioSystem, SceneAudioDesc settings);
    void ApplyPhase(const std::optional<SceneAudioDesc>& bgm);
    void Release();
    const SceneAudioDesc& Settings() const { return mSettings; }

private:
    void UpdateMusic();
    std::optional<SceneAudioDesc> mPhaseBGM;
    AudioSystem* mAudioSystem = nullptr;
    SceneAudioDesc mSettings;
};

} // namespace toy::kit
