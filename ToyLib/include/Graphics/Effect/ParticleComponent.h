#pragma once

#include "Graphics/VisualComponent.h"
#include "Graphics/Effect/ParticleEmitter.h"

#include <memory>

namespace toy
{

class IParticleBackend;
class RenderQueue;

//=============================================================================
// ParticleComponent
//  Actor に取り付ける粒子エフェクト。生成時の描画 API に合わせてバックエンドを選ぶ。
//  描画レイヤーと合成方法を設定し、粒子の更新と描画データの生成はバックエンドに委ねる。
//=============================================================================
class ParticleComponent : public VisualComponent
{
public:
    ParticleComponent(class Actor* owner, int drawOrder = 20);
    ~ParticleComponent() override;

    // Configure は設定を保持して停止する。GPU 初期化は再生開始時に行う。
    bool Configure(const ParticleDesc& desc);
    Vector3 GetEmitterPosition() const;
    void Play();
    void Pause() { mEmitter.Pause(); }
    void Resume() { mEmitter.Resume(); }
    // Stop は発生を止めて残った粒子の寿命を待つ。すぐに非表示にする場合は Clear を使う。
    void Stop() { mEmitter.Stop(); }
    void Clear() { mEmitter.Clear(); }
    void Restart();
    const char* BackendName() const;
    size_t BufferBytes() const;
    const ParticleEmitter& Emitter() const { return mEmitter; }

    void OnUpdate(float deltaTime) override;
    void GatherRenderItems(RenderQueue& outQueue) override;

private:
    ParticleEmitter mEmitter;
    bool mConfigured = false;
    std::unique_ptr<IParticleBackend> mBackend;
};

} // namespace toy
