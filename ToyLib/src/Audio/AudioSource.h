#pragma once

#include <AL/al.h>
#include <AL/alc.h>

namespace toy::detail {

// ソースは生成したコンテキストでのみ操作する。バッファより先に解放する。
class AudioSource
{
public:
    AudioSource() = default;
    AudioSource(const AudioSource&) = delete;
    AudioSource& operator=(const AudioSource&) = delete;
    ~AudioSource() { Reset(); }

    bool Create()
    {
        if (mId)
        {
            return Valid();
        }
        mContext = alcGetCurrentContext();
        if (!mContext)
        {
            return false;
        }
        alGenSources(1, &mId);
        if (!mId)
        {
            alGetError();
        }
        return mId != 0;
    }

    bool Valid() const { return mId && mContext == alcGetCurrentContext(); }
    ALuint Id() const { return mId; }
    ALint State() const
    {
        ALint state = AL_STOPPED;
        if (Valid())
        {
            alGetSourcei(mId, AL_SOURCE_STATE, &state);
        }
        return state;
    }

    void Reset()
    {
        if (Valid())
        {
            alDeleteSources(1, &mId);
        }
        mId = 0;
        mContext = nullptr;
    }

private:
    ALuint mId{};
    ALCcontext* mContext{};
};

} // namespace toy::detail
