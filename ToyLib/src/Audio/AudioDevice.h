#pragma once

#include "Utils/Log.h"
#include "Utils/MathUtil.h"
#include <AL/al.h>
#include <AL/alc.h>

namespace toy::detail {

// 音声の出力先を初期化し、再生側が使用するデバイスの寿命を管理する。
class AudioDevice
{
public:
    AudioDevice() = default;
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;
    ~AudioDevice() { Close(); }

    bool Ready() const { return mContext && alcGetCurrentContext() == mContext; }

    void Open(float volume)
    {
        if (mContext)
        {
            return;
        }
        mDevice = alcOpenDevice(nullptr);
        if (mDevice)
        {
            mContext = alcCreateContext(mDevice, nullptr);
        }
        if (!mContext || !alcMakeContextCurrent(mContext))
        {
            LogError("[AudioDevice] OpenAL initialization failed");
            Close();
            return;
        }
        alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
        SetVolume(volume);
    }

    void Close()
    {
        if (Ready())
        {
            alcMakeContextCurrent(nullptr);
        }
        if (mContext)
        {
            alcDestroyContext(mContext);
        }
        if (mDevice)
        {
            alcCloseDevice(mDevice);
        }
        mContext = nullptr;
        mDevice = nullptr;
    }

    void SetVolume(float volume)
    {
        if (Ready())
        {
            alListenerf(AL_GAIN, volume);
        }
    }

private:
    ALCdevice* mDevice{};
    ALCcontext* mContext{};
};

inline void UpdateListener(const Matrix4& viewInverse)
{
    const auto pos = viewInverse.GetTranslation();
    const auto up = viewInverse.GetYAxis();
    const auto forward = viewInverse.GetZAxis() * -1.f;
    const ALfloat orientation[]{forward.x, forward.y, forward.z, up.x, up.y, up.z};
    alListener3f(AL_POSITION, pos.x, pos.y, pos.z);
    alListenerfv(AL_ORIENTATION, orientation);
    alListener3f(AL_VELOCITY, 0, 0, 0);
}

} // namespace toy::detail
