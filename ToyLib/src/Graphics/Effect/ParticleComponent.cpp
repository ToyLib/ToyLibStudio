#include "Render/RenderQueue.h"
#include "Render/RenderItem.h"
#include "Render/RenderItemPayloads.h"
#include "ParticleInitial.h"
#include "Graphics/Effect/ParticleComponent.h"

#include "Graphics/Effect/IParticleBackend.h"
#include "../../Render/RenderResourceFactory.h"

namespace toy
{

ParticleComponent::ParticleComponent(Actor* owner, int drawOrder)
    : VisualComponent(owner, drawOrder, VisualLayer::Effect3D)
    , mBackend(render::CreateParticleBackend(owner))
{
}

ParticleComponent::~ParticleComponent() = default;

bool ParticleComponent::Configure(const ParticleDesc& desc)
{
    if (!mEmitter.Configure(desc))
    {
        return false;
    }
    mConfigured = true;
    SetBlendAdd(desc.render.additive);
    return true;
}

Vector3 ParticleComponent::GetEmitterPosition() const
{
    return particle::Origin(mEmitter.Settings(), *GetOwner());
}

void ParticleComponent::Play()
{
    if (mEmitter.State() == ParticleState::Paused)
    {
        Resume();
    }
    else if (!mEmitter.Emitting())
    {
        Restart();
    }
}

void ParticleComponent::Restart()
{
    if (!mConfigured || !mBackend)
    {
        return;
    }
    mBackend->Initialize(mEmitter.Settings());
    mEmitter.Restart();
}

void ParticleComponent::OnUpdate(float dt)
{
    if (mBackend && mEmitter.Advance(dt))
    {
        mBackend->Update({dt, mEmitter.Elapsed(), GetEmitterPosition(),
                          mEmitter.Emitting()});
    }
}

void ParticleComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mBackend || !IsVisible() || !mEmitter.Visible() || !GetTexture())
    {
        return;
    }
    auto& renderer = *GetOwner()->GetApp()->GetRenderer();
    const auto& desc = mEmitter.Settings();
    RenderItem item{};
    if (!mBackend->BindGeometry(item))
    {
        return;
    }

    ParticlePayload payload{};
    payload.cameraRight = renderer.GetInvViewMatrix().GetXAxis();
    payload.cameraUp = renderer.GetInvViewMatrix().GetYAxis();
    payload.tint = desc.render.tint;
    payload.opacity = desc.render.opacity;
    payload.particleLifeMax = desc.particle.lifetime;
    payload.particleSize = desc.particle.size * (desc.render.useActorScale ? GetOwner()->GetScale() : 1.f);
    item.payloadIndex = queue.PushParticlePayload(payload);
    item.pass = RenderPass::World;
    item.layer = GetLayer();
    item.drawOrder = GetDrawOrder();
    item.type = RenderItemType::Particle;
    item.depthTest = true;
    item.depthWrite = false;
    item.blend = desc.render.additive ? BlendMode::Additive : BlendMode::Alpha;
    item.frontFace = FrontFace::CCW;
    item.texture.ptr = GetTexture().get();
    item.textureUnit = 0;
    item.world = Matrix4::Identity;
    item.viewProj = renderer.GetViewMatrix() * renderer.GetProjectionMatrix();
    item.instanceCount = static_cast<int>(desc.emission.capacity);
    item.topology = PrimitiveTopology::Triangles;
    item.indexCount = 6;
    item.pipeline = renderer.GetDrawPipeline(item, "Particle");
    queue.Push(item);
}

const char* ParticleComponent::BackendName() const { return mBackend ? mBackend->Name() : "None"; }
size_t ParticleComponent::BufferBytes() const { return mBackend ? mBackend->BufferBytes() : 0; }
} // namespace toy
