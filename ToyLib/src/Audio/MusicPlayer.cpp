#include "MusicPlayer.h"
#include "Asset/AssetManager.h"
#include <filesystem>

namespace toy::detail {

MusicStream* MusicPlayer::ActiveStream() const
{
    for (auto it = mTracks.rbegin(); it != mTracks.rend(); ++it)
    {
        if (*it)
        {
            return it->get();
        }
    }
    return nullptr;
}

void MusicPlayer::Replace(MusicLayer layer, std::unique_ptr<MusicStream> next)
{
    auto* previous = ActiveStream();
    // 切り替え完了まで旧ストリームを next に保持する。
    mTracks.at(static_cast<size_t>(layer)).swap(next);
    auto* current = ActiveStream();
    if (current == previous)
    {
        return;
    }
    if (previous)
    {
        alSourcePause(previous->source.Id());
    }
    if (current)
    {
        current->Gain(mVolume);
        current->Update(0, mVolume);
    }
}

bool MusicPlayer::PlayLogical(MusicLayer layer, const std::string& logical, MusicParams params)
{
    const auto [mount, path] = mAssets.SplitPath(logical);
    return !mount.empty() && Play(layer, mount, path, params);
}

bool MusicPlayer::Play(MusicLayer layer, const std::string& mount, const std::string& path, MusicParams params)
{
    if (!mEnabled || !mDevice.Ready())
    {
        return false;
    }
    auto music = mAssets.GetMusic(mount, path);
    if (!music)
    {
        return false;
    }
    auto* previous = Track(layer);
    if (layer == MusicLayer::Scene && previous && previous->music == music)
    {
        SetLayerVolume(layer, params.volume);
        return true;
    }
    auto next = std::make_unique<MusicStream>();
    if (!next->Init(std::move(music), params.volume, params.fadeInSec))
    {
        return false;
    }
    Replace(layer, std::move(next));
    return true;
}

bool MusicPlayer::IsPlaying(MusicLayer layer) const
{
    auto* stream = Track(layer);
    return stream && stream->source.State() == AL_PLAYING;
}

void MusicPlayer::SetEnabled(bool enabled)
{
    mEnabled = enabled;
    if (!enabled)
    {
        StopAll();
    }
}

void MusicPlayer::SetVolume(float volume)
{
    mVolume = std::clamp(volume, 0.f, 1.f);
    if (auto* stream = ActiveStream())
    {
        stream->Gain(mVolume);
    }
}

void MusicPlayer::SetLayerVolume(MusicLayer layer, float volume)
{
    if (auto* stream = Track(layer))
    {
        stream->volume = std::clamp(volume, 0.f, 1.f);
        stream->Gain(mVolume);
    }
}

void MusicPlayer::FillStats(AudioStats& stats) const
{
    const auto describe = [this](MusicLayer layer) {
        AudioStats::Track track;
        if (auto* stream = Track(layer))
        {
            track.file = std::filesystem::path(stream->music->GetFilePath()).filename().string();
            const auto state = stream->source.State();
            track.playing = state == AL_PLAYING;
            track.paused = state == AL_PAUSED;
        }
        return track;
    };
    stats.musicEnabled = mEnabled;
    stats.musicVolume = mVolume;
    stats.scene = describe(MusicLayer::Scene);
    stats.overrideTrack = describe(MusicLayer::Override);
    stats.preview = describe(MusicLayer::Preview);
}

} // namespace toy::detail
