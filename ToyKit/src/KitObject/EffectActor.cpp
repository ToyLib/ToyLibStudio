#include "KitParticle/ParticleRuntime.h"
#include "KitObject/EffectActor.h"

#include "Engine/Core/Application.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "KitObject/StaticObject.h"

namespace toy::kit {

// 親 Actor が破棄された後も、子から無効なポインタを参照しない。
class EffectActor::ParentLifetime final : public Component
{
public:
    explicit ParentLifetime(Actor* owner)
        : Component(owner), token(std::make_shared<Actor* const>(owner))
    {
    }

    const std::shared_ptr<Actor* const> token;
};

EffectActor::EffectActor(Application* app, const EffectActorDesc& desc, const Vector3& position)
    : Actor(app)
{
    SetPosition(position);
    desc.Attach(*this);
}

EffectActor::EffectActor(Application* app, const EffectActorDesc& desc, StaticObject& parent,
                           const Vector3& localOffset)
    : Actor(app), mLocalOffset(localOffset)
{
    auto* parentActor = parent.GetActor();
    auto* lifetime = parentActor->GetComponent<ParentLifetime>();
    if (!lifetime)
    {
        lifetime = parentActor->CreateComponent<ParentLifetime>();
    }
    mParent.emplace(lifetime->token);
    SetPosition(Vector3::Transform(mLocalOffset, parentActor->GetWorldTransform()));
    desc.Attach(*this);
}

void EffectActor::OnUpdate(float)
{
    // 単独配置なら位置を維持する。親に取り付けた場合は親の消滅に合わせて破棄する。
    if (!mParent)
    {
        return;
    }
    const auto parent = mParent->lock();
    if (!parent || (*parent)->GetState() == State::Dead)
    {
        DestroyActor();
        return;
    }
    SetPosition(Vector3::Transform(mLocalOffset, (*parent)->GetWorldTransform()));
}

EffectAttachment EffectActorDesc::Attach(Actor& actor, bool play) const
{
    actor.SetScale(scale);
    EffectAttachment result;
    if (particle)
    {
        auto definition = *particle;
        if (light) definition.light = light;
        result.particle = AttachParticle(actor, definition, {}, nullptr, play);
    }
    else if (light && light->enabled && light->IsValid())
    {
        result.light = ApplyLocalLight(actor, *light);
        result.light->SetEnabled(play);
    }
    return result;
}

void EffectAttachment::SetVisible(bool visible) const
{
    if (particle)
    {
        if (visible) particle->Play();
        else particle->Clear();
    }
    if (light) light->SetEnabled(visible);
}

} // namespace toy::kit
