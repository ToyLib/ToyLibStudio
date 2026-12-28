#pragma once

#include "Graphics/Effect/ParticleEmitter.h"

namespace toy
{

class Actor;
struct RenderItem;

//=============================================================================
// IParticleBackend
//  再生状態は ParticleEmitter が管理する。
//  更新用バッファやシェーダーの扱いは描画 API ごとの実装に任せる。
//=============================================================================
class IParticleBackend
{
public:
    explicit IParticleBackend(Actor* owner)
        : mOwner(owner)
    {
    }

    virtual ~IParticleBackend() = default;

    virtual void Initialize(const ParticleDesc& desc) = 0;

    virtual void Update(const ParticleFrameParams& frame) = 0;

    virtual bool BindGeometry(RenderItem& item) = 0;
    virtual const char* Name() const = 0;
    virtual size_t BufferBytes() const = 0;

protected:
    Actor* GetOwner() const
    {
        return mOwner;
    }

private:
    Actor* mOwner{};
};

} // namespace toy
