#pragma once

#include "Audio/AudioSystem.h"
#include "AudioDevice.h"
#include "AudioSource.h"
#include "SourcePosition.h"
#include "Asset/AssetManager.h"
#include "Asset/Audio/SoundEffect.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace toy::detail {

// 再生単位でバッファを保持する。破棄順は OpenAL ソース、次に効果音。
class EffectVoice
{
public:
    bool Start(std::shared_ptr<SoundEffect> sound, float volume, bool loop, const Vector3* position)
    {
        if (!mSource.Create())
        {
            return false;
        }
        if (mSound)
        {
            alSourceStop(mSource.Id());
        }
        alSourcei(mSource.Id(), AL_BUFFER, sound->mBuffer);
        mSound = std::move(sound);
        SetVolume(volume);
        SetLoop(loop);
        SetSpatial(position);
        alSourcePlay(mSource.Id());
        return Playing();
    }

    bool Playing() const { return mSource.State() == AL_PLAYING; }
    void Stop()
    {
        mSource.Reset();
        mSound.reset();
    }
    void SetVolume(float volume) { alSourcef(mSource.Id(), AL_GAIN, std::clamp(volume, 0.f, 1.f)); }
    void SetLoop(bool loop) { alSourcei(mSource.Id(), AL_LOOPING, loop ? AL_TRUE : AL_FALSE); }
    void SetSpatial(const Vector3* pos)
    {
        if (pos)
        {
            SetSource3D(mSource.Id(), pos->x, pos->y, pos->z);
        }
        else
        {
            SetSource2D(mSource.Id());
        }
    }
    void Move(const Vector3& pos) { alSource3f(mSource.Id(), AL_POSITION, pos.x, pos.y, pos.z); }

private:
    std::shared_ptr<SoundEffect> mSound;
    AudioSource mSource;
};

// 効果音ごとの再生を管理し、複数の音を重ねて鳴らせるようにする。
class SoundEffectPlayer
{
public:
    SoundEffectPlayer(AssetManager& assets, AudioDevice& device) : mAssets(assets), mDevice(device) {}
    void SetEnabled(bool enabled) { mEnabled = enabled; }
    void Clear() { mVoices.clear(); }

    // Component は弱参照だけを持つ。自然終了とデバイス終了の両方で解放できる。
    void Play(const std::string& mount, const std::string& path, float volume, const Vector3* position,
              std::weak_ptr<EffectVoice>* component = nullptr, bool loop = false)
    {
        if (!mEnabled || !mDevice.Ready())
        {
            return;
        }
        auto sound = mAssets.GetSoundEffect(mount, path);
        if (!sound)
        {
            return;
        }

        auto voice = component ? component->lock() : nullptr;
        const bool fresh = !voice;
        if (fresh)
        {
            voice = std::make_shared<EffectVoice>();
        }
        if (!voice->Start(std::move(sound), volume, loop, position))
        {
            return;
        }
        if (fresh)
        {
            mVoices.push_back({voice, component != nullptr});
        }
        if (component)
        {
            *component = voice;
        }
    }

    void FillStats(AudioStats& stats) const
    {
        stats.effectsEnabled = mEnabled;
        for (const auto& entry : mVoices)
        {
            if (!entry.voice->Playing())
            {
                continue;
            }
            if (entry.component)
            {
                ++stats.components;
            }
            else
            {
                ++stats.oneShots;
            }
        }
    }

    void Update()
    {
        std::erase_if(mVoices, [](const Entry& entry) { return !entry.voice->Playing(); });
    }

private:
    struct Entry
    {
        std::shared_ptr<EffectVoice> voice;
        bool component;
    };
    AssetManager& mAssets;
    AudioDevice& mDevice;
    bool mEnabled{true};
    std::vector<Entry> mVoices;
};

} // namespace toy::detail
