#pragma once
#include "Audio/AudioSystem.h"
#include "MusicStream.h"
#include "AudioDevice.h"
#include <array>

namespace toy::detail {

// BGM の再生状態を保持し、曲の切り替えと停止を処理する。
class MusicPlayer
{
public:
    MusicPlayer(AssetManager& assets, AudioDevice& device) : mAssets(assets), mDevice(device) {}
    bool PlayLogical(MusicLayer layer, const std::string& logical, MusicParams params);
    bool Play(MusicLayer layer, const std::string& mount, const std::string& path, MusicParams params);
    void Stop(MusicLayer layer) { Replace(layer, nullptr); }
    void StopAll() { mTracks = {}; }
    bool IsPlaying(MusicLayer layer) const;
    void SetEnabled(bool enabled);
    void SetVolume(float volume);
    float Volume() const { return mVolume; }
    void SetLayerVolume(MusicLayer layer, float volume);
    void FillStats(AudioStats& stats) const;
    void Update(float dt)
    {
        if (auto* stream = ActiveStream())
        {
            stream->Update(dt, mVolume);
        }
    }

private:
    MusicStream* ActiveStream() const;
    MusicStream* Track(MusicLayer layer) const { return mTracks.at(static_cast<size_t>(layer)).get(); }
    void Replace(MusicLayer layer, std::unique_ptr<MusicStream> next);

    AssetManager& mAssets;
    AudioDevice& mDevice;
    std::array<std::unique_ptr<MusicStream>, 3> mTracks;
    bool mEnabled{true};
    float mVolume{1};
};

} // namespace toy::detail
