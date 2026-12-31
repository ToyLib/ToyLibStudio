#include "Audio/AudioSystem.h"
#include "MusicPlayer.h"
#include "SoundEffectPlayer.h"
#include <algorithm>

namespace toy {

AudioSystem::AudioSystem(AssetManager& assets)
    : mDevice(std::make_unique<detail::AudioDevice>())
    , mMusic(std::make_unique<detail::MusicPlayer>(assets, *mDevice))
    , mEffects(std::make_unique<detail::SoundEffectPlayer>(assets, *mDevice))
{
}

AudioSystem::~AudioSystem() = default;

//--------------------------------------
// OpenAL 初期化 / 後始末
//--------------------------------------
void AudioSystem::Initialize()
{
    mDevice->Open(mMasterVolume);
}

void AudioSystem::Shutdown()
{
    StopAllMusic();
    mEffects->Clear();
    mDevice->Close();
}

//--------------------------------------
// 全体設定
//--------------------------------------
void AudioSystem::SetSEEnabled(bool enable)
{
    mEffects->SetEnabled(enable);
}

void AudioSystem::SetMasterVolume(float volume)
{
    mMasterVolume = std::clamp(volume, 0.0f, 1.0f);

    // 再生中の SE、ループ音、BGM にも一度だけ適用する。
    mDevice->SetVolume(mMasterVolume);
}

//--------------------------------------
// 音楽と効果音
//--------------------------------------
void AudioSystem::SetMusicEnabled(bool enabled) { mMusic->SetEnabled(enabled); }
void AudioSystem::SetMusicVolume(float volume) { mMusic->SetVolume(volume); }
float AudioSystem::GetMusicVolume() const { return mMusic->Volume(); }

bool AudioSystem::PlayLogicalMusic(MusicLayer layer, const std::string& logical, MusicParams params)
{
    // フレーム末の更新を待たず、曲の切り替え前に終了済みの音源を返す。
    mEffects->Update();
    return mMusic->PlayLogical(layer, logical, params);
}

bool AudioSystem::PlayMusic(MusicLayer layer, const std::string& mount, const std::string& path,
                            MusicParams params)
{
    mEffects->Update();
    return mMusic->Play(layer, mount, path, params);
}

void AudioSystem::StopMusic(MusicLayer layer) { mMusic->Stop(layer); }
void AudioSystem::StopAllMusic() { mMusic->StopAll(); }
bool AudioSystem::IsPlaying(MusicLayer layer) const { return mMusic->IsPlaying(layer); }
void AudioSystem::SetLayerVolume(MusicLayer layer, float volume) { mMusic->SetLayerVolume(layer, volume); }

void AudioSystem::PlaySE(const std::string& mount, const std::string& path, SoundParams params)
{
    mEffects->Play(mount, path, params.volume, nullptr);
}

void AudioSystem::PlaySE3D(const std::string& mount, const std::string& path, const Vector3& position,
                           SoundParams params)
{
    mEffects->Play(mount, path, params.volume, &position);
}

AudioStats AudioSystem::GetStats() const
{
    AudioStats stats;
    stats.ready = mDevice->Ready();
    stats.masterVolume = mMasterVolume;
    mMusic->FillStats(stats);
    mEffects->FillStats(stats);
    return stats;
}

void AudioSystem::Update(float deltaTime, const Matrix4& invViewMatrix)
{
    if (!mDevice->Ready())
    {
        return;
    }
    detail::UpdateListener(invViewMatrix);
    mMusic->Update(deltaTime);
    mEffects->Update();
}

} // namespace toy
