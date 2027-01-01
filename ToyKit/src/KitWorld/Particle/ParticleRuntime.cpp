#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Asset/AssetManager.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"

namespace toy::kit {

namespace {
// 光源は粒子単位で所有する。Emitter の実際の座標と再生状態を描画時に参照し、
// Stop 後の残存期間、Pause、Clear、カメラ追従に別のタイマーや更新処理を持たせない。
template<class Base>
class EmitterLight final : public Base
{
public:
    explicit EmitterLight(ParticleComponent& effect) : Base(effect.GetOwner()), mEffect(effect) {}

    bool IsEnabled() const override
    {
        return Base::IsEnabled() && mEffect.IsVisible() && mEffect.Emitter().Visible();
    }
    Vector3 GetPosition() const override
    {
        return mEffect.GetEmitterPosition() +
               Vector3::Transform(this->GetLocalOffset(), this->GetOwner()->GetWorldTransform(), 0.f);
    }
private:
    ParticleComponent& mEffect;
};

class ParticleAttachment final : public ParticleComponent
{
public:
    using ParticleComponent::ParticleComponent;
    void SetLight(const std::optional<LocalLightDesc>& light, const ParticleRef& ref)
    {
        if (!light || !ref.useLight)
        {
            mLight.reset();
            return;
        }
        const bool spot = light->type == LocalLightType::Spot;
        if (!mLight || spot != (dynamic_cast<SpotLightComponent*>(mLight.get()) != nullptr))
        {
            mLight.reset();
            if (spot)
            {
                mLight = std::make_unique<EmitterLight<SpotLightComponent>>(*this);
            }
            else
            {
                mLight = std::make_unique<EmitterLight<PointLightComponent>>(*this);
            }
        }
        auto d = *light;
        d.position *= ref.scale;
        d.target *= ref.scale;
        ConfigureLocalLight(*mLight, d);
    }
private:
    std::unique_ptr<PointLightComponent> mLight;
};
}

//=============================================================================
// パーティクルの取り付け
//  同じ Actor のコンポーネントだけを再利用できる。
//  定義内の位置と大きさに配置倍率を適用してから、配置先のオフセットを加える。
//=============================================================================
ParticleComponent* AttachParticle(Actor& actor, const ParticleEffectDesc& definition, const ParticleRef& ref, ParticleComponent* reuse, bool play)
{
    const auto& texture = definition.texture;
    if (texture.empty() || (reuse && reuse->GetOwner() != &actor))
    {
        return nullptr;
    }
    const auto [textureMount, textureRelative] = actor.GetApp()->GetAssetManager()->SplitPath(texture);
    auto tex = actor.GetApp()->GetAssetManager()->GetTexture(textureMount, textureRelative);
    if (!tex)
    {
        return nullptr;
    }
    // 定義を共有する他の配置に影響しないよう、倍率とオフセットはコピーに適用する。
    // 配置側の位置はそのまま使い、定義側の相対位置だけを拡大・縮小する。
    auto d = definition.desc;
    d.emission.worldSpaceOffset = true;
    d.field.followCamera = ref.followCamera;
    d.particle.size *= ref.scale;
    d.field.extent = d.field.extent * ref.scale;
    d.emission.offset = ref.offset + d.emission.offset * ref.scale;
    if (!d.IsValid())
    {
        return nullptr;
    }
    auto* effect = dynamic_cast<ParticleAttachment*>(reuse);
    if (reuse && !effect)
    {
        return nullptr;
    }
    if (!effect)
    {
        effect = actor.CreateComponent<ParticleAttachment>();
    }
    effect->SetLight(definition.light, ref);
    effect->SetTexture(tex);
    effect->Configure(d);
    if (play)
    {
        effect->Play();
    }
    return effect;
}
}
