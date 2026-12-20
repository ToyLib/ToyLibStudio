#pragma once

#include <string>

namespace toy { class AudioSystem; enum class MusicLayer; }

namespace toy::kit {

enum class BGMMode { Play, Stop, Continue };
inline constexpr const char* BGMModeNames[] = {"Play", "Stop", "Continue"};

struct SceneAudioDesc
{
    bool Valid() const;
    bool Play(AudioSystem& audio, MusicLayer layer) const;
    bool operator==(const SceneAudioDesc&) const = default;
    BGMMode mode { BGMMode::Continue };
    std::string file;
    float volume    { 1 };
    float fadeInSec { 0 };
};

SceneAudioDesc ParseSceneAudio(const std::string& json);
std::string SceneAudioJson(const SceneAudioDesc& desc);

// 通常曲はシーンをまたいで継続できる。試聴と一時上書きは保存しない。
class SceneAudio
{
public:
    void Init(AudioSystem* audioSystem, const std::string& path);
    void Release();
    const SceneAudioDesc& Settings() const { return mSettings; }
    bool IsCodeDefined() const { return mCodeDefined; }
    const std::string& Path() const { return mPath; }
    bool Reload();
    bool Save(const SceneAudioDesc& settings);
    static bool SaveAs(const std::string& path, const SceneAudioDesc& settings);

private:
    friend class IScene;
    void InitFromCode(AudioSystem* audioSystem, SceneAudioDesc settings);
    bool mCodeDefined = false;
    void Apply();
    AudioSystem* mAudioSystem = nullptr;
    SceneAudioDesc mSettings;
    std::string mPath, mSource;
};

} // namespace toy::kit
