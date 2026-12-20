#pragma once
#include "Graphics/Effect/ParticleDesc.h"
#include <algorithm>

namespace toy {
enum class ParticleState { Stopped, Playing, Paused, Draining };

struct ParticleFrameParams
{
    float deltaTime;
    float elapsed;
    Vector3 origin;
    bool emitting;
};

// 停止後は新規発生を止め、最後に生まれた粒子の寿命を上限に更新を続ける。
class ParticleEmitter
{
public:
    bool Configure(const ParticleDesc& desc)
    {
        if (!desc.IsValid())
        {
            return false;
        }
        mDesc = desc;
        Clear();
        return true;
    }
    const ParticleDesc& Settings() const { return mDesc; }
    ParticleState State() const { return mPaused ? ParticleState::Paused : mState; }
    float Elapsed() const { return mTime; }
    bool Visible() const { return mState != ParticleState::Stopped; }
    bool Emitting() const { return mState == ParticleState::Playing; }

    void Restart()
    {
        Clear();
        mState = ParticleState::Playing;
    }
    void Pause()
    {
        if (Visible())
        {
            mPaused = true;
        }
    }
    void Resume() { mPaused = false; }
    void Stop()
    {
        if (Emitting())
        {
            mState = ParticleState::Draining;
        }
        mPaused = false;
    }
    void Clear()
    {
        mPaused = false;
        mState = ParticleState::Stopped;
        mTime = mDrain = 0.f;
    }
    bool Advance(float dt)
    {
        if (mPaused || !Visible() || !std::isfinite(dt) || dt <= 0.f)
        {
            return false;
        }
        mTime += dt;
        if (!Emitting())
        {
            mDrain += dt;
        }
        else if (mDesc.emission.duration > 0.f && mTime >= mDesc.emission.duration)
        {
            Stop();
            mDrain = mTime - mDesc.emission.duration;
        }
        if (mDrain >= mDesc.particle.lifetime)
        {
            mState = ParticleState::Stopped;
        }
        return Visible();
    }

private:
    ParticleDesc mDesc;
    ParticleState mState = ParticleState::Stopped;
    bool mPaused = false;
    float mTime = 0.f;
    float mDrain = 0.f;
};
} // namespace toy
