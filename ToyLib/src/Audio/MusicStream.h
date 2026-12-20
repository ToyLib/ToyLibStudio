#pragma once

#include "AudioSource.h"
#include "SourcePosition.h"
#include "Asset/Audio/Music.h"
#include <algorithm>
#include <memory>

namespace toy::detail {

// 1 曲分のデコーダとキュー。試聴中も元の曲のキューには触らない。
struct MusicStream
{
    std::shared_ptr<Music> music;
    MusicDecoder decoder;
    detail::AudioSource source;
    static constexpr int bufferCount { 4 };
    ALuint buffers[bufferCount]{};
    alignas(short) unsigned char pcm[32 * 1024]{};
    float volume    { 1 };
    float fadeInSec { 0 };
    float elapsed   { 0 };

    ~MusicStream()
    {
        source.Reset();
        if (buffers[0])
        {
            alDeleteBuffers(bufferCount, buffers);
        }
    }

    bool Queue(ALuint buffer)
    {
        auto bytes = decoder.ReadChunk(pcm, sizeof(pcm));
        if (!bytes)
        {
            decoder.Rewind();
            bytes = decoder.ReadChunk(pcm, sizeof(pcm));
        }
        // 先頭に戻してもデータがなければ、空のバッファをキューに積まずに終了する。
        if (!bytes)
        {
            return false;
        }
        const ALenum format = decoder.GetChannels() == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16;
        alBufferData(buffer, format, pcm, static_cast<ALsizei>(bytes), static_cast<ALsizei>(decoder.GetRate()));
        alSourceQueueBuffers(source.Id(), 1, &buffer);
        return true;
    }

    bool Init(std::shared_ptr<Music> track, float gain, float fade)
    {
        if (!track || !decoder.Open(track->GetFilePath()) ||
            (decoder.GetChannels() != 1 && decoder.GetChannels() != 2))
        {
            return false;
        }
        music = std::move(track);
        volume = std::clamp(gain, 0.f, 1.f);
        fadeInSec = fade;
        if (!source.Create())
        {
            return false;
        }
        alGenBuffers(bufferCount, buffers);
        if (!buffers[0])
        {
            return false;
        }
        detail::SetSource2D(source.Id());
        for (auto buffer : buffers)
        {
            if (!Queue(buffer))
            {
                return false;
            }
        }
        ALint queued = 0;
        alGetSourcei(source.Id(), AL_BUFFERS_QUEUED, &queued);
        return queued > 0;
    }

    void Gain(float global) const
    {
        const float fade = fadeInSec > 0 ? std::min(1.f, elapsed / fadeInSec) : 1.f;
        alSourcef(source.Id(), AL_GAIN, global * volume * fade);
    }

    void Update(float dt, float global)
    {
        if (elapsed < fadeInSec)
        {
            elapsed += dt;
            Gain(global);
        }
        ALint processed = 0;
        alGetSourcei(source.Id(), AL_BUFFERS_PROCESSED, &processed);
        while (processed-- > 0)
        {
            ALuint buffer = 0;
            alSourceUnqueueBuffers(source.Id(), 1, &buffer);
            Queue(buffer);
        }
        ALint state = 0;
        alGetSourcei(source.Id(), AL_SOURCE_STATE, &state);
        if (state != AL_PLAYING)
        {
            alSourcePlay(source.Id());
        }
    }
};

} // namespace toy::detail
