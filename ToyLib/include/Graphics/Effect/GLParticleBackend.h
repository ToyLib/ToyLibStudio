#pragma once

#include "Graphics/Effect/IParticleBackend.h"

#include <memory>
#include <string>

namespace toy
{

class GLShader;
class VisualComponent;
class RenderQueue;

// OpenGL の Transform Feedback で粒子の状態を更新し、描画に使う頂点データを GPU 上に保持する。
class GLParticleBackend : public IParticleBackend
{
public:
    explicit GLParticleBackend(class Actor* owner);
    ~GLParticleBackend() override;

    void Initialize(const ParticleDesc& desc) override;

    void Update(const ParticleFrameParams& frame) override;

    bool BindGeometry(RenderItem& item) override;
    const char* Name() const override { return "GL Transform Feedback"; }
    size_t BufferBytes() const override;

private:


    void InitIfNeeded();
    void ReleaseGL();

    void InitQuadGeometry();
    void InitUpdateVAO();
    void InitRenderVAO();
    void InitParticleBuffers(bool warmStart);
    void UpdateParticlesGPU(float deltaTime);

    unsigned int CurrentSrcVBO() const;
    unsigned int CurrentDstVBO() const;

    void BindUpdateAttributes(unsigned int srcVBO);
    void BindInstanceAttributes(unsigned int srcVBO);

private:
    GLShader*   mUpdateShader{};
    std::string mUpdatePipelineName;

    ParticleDesc mDesc{};
    ParticleFrameParams mFrame{};
    bool  mInitialized{};
    bool  mPingPong{};

    unsigned int mQuadVBO{};
    unsigned int mQuadIBO{};

    unsigned int mParticleVBO_A{};
    unsigned int mParticleVBO_B{};

    unsigned int mUpdateVAO{};
    unsigned int mRenderVAO{};

};

} // namespace toy
