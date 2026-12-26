// Audio/AudioSystem.h
#pragma once

#include <string>
#include <memory>

#include "Asset/AssetMountTable.h"
#include "Utils/MathUtil.h"      // Matrix4 / Vector3

namespace toy {
namespace detail { class MusicPlayer; class AudioDevice; class SoundEffectPlayer; }

// F4 の表示時にだけ取得する。ファイル名はマウント先の絶対パスを含まない。
struct AudioStats
{
    struct Track
    {
        std::string file;
        bool playing{};
        bool paused{};
    };
    Track scene, overrideTrack, preview;
    bool ready{}, effectsEnabled{}, musicEnabled{};
    float masterVolume{}, musicVolume{};
    unsigned oneShots{}, components{};
};

// 後ろの層ほど優先。上位を解除すると一時停止していた下位の曲を再開する。
enum class MusicLayer { Scene, Override, Preview };

struct MusicParams
{
    float volume{1};
    float fadeInSec{0};
};

struct SoundParams
{
    float volume{1};
};

// 音声デバイスの寿命と、BGM・効果音それぞれの再生をまとめて管理する。
class AudioSystem
{
public:
    explicit AudioSystem(class AssetManager& assets);
    ~AudioSystem();

    // Scene の同一曲は再開位置を保ち、音量だけ変更する。
    bool PlayLogicalMusic(MusicLayer layer, const std::string& logical, MusicParams params = {});
    bool PlayMusic(MusicLayer layer, const std::string& mount, const std::string& path,
                   MusicParams params = {});
    // 一時的な曲を終えるときはその層だけを止める。下位の曲も破棄する場合は StopAllMusic() を使う。
    void StopMusic(MusicLayer layer);
    void StopAllMusic();
    bool IsPlaying(MusicLayer layer) const;
    void SetLayerVolume(MusicLayer layer, float volume);

    // 単発音。3D は開始位置に固定し、追従音とループ音には SoundComponent を使う。
    void PlaySE(const std::string& mount, const std::string& path, SoundParams params = {});
    void PlaySE3D(const std::string& mount, const std::string& path, const Vector3& position,
                  SoundParams params = {});

    void SetMusicEnabled(bool enabled);
    void SetSEEnabled(bool enabled);
    void SetMasterVolume(float volume);
    void SetMusicVolume(float volume);
    float GetMasterVolume() const { return mMasterVolume; }
    float GetMusicVolume() const;
    AudioStats GetStats() const;

private:
    friend class Application;
    void Initialize();
    void Shutdown();
    void Update(float deltaTime, const Matrix4& invViewMatrix);

    friend class SoundComponent;
    // メンバーは逆順に破棄され、デバイスはすべての再生ソースより長く生存する。
    std::unique_ptr<detail::AudioDevice> mDevice;
    std::unique_ptr<detail::MusicPlayer> mMusic;
    std::unique_ptr<detail::SoundEffectPlayer> mEffects;
    float mMasterVolume{1.0f};
};

} // namespace toy
