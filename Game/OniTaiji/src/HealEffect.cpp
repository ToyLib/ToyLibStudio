#include "HealEffect.h"
#include "KitParticle/ParticleDefinition.h"

#include <cmath>

namespace onitaiji {

namespace {

constexpr float kDurationSec = 2.0f;
constexpr float kStartHeight = 5.0f;
constexpr float kFallSpeed   = 2.5f;   // m/s。2秒で足元まで降りる
constexpr float kRadius      = 2.0f;
constexpr float kTurnDegSec  = 480.0f; // 1秒あたりの回転角

toy::kit::ProjectileDesc MakeHealDesc(toy::Application* app)
{
    toy::kit::ProjectileDesc desc;
    const auto p = toy::kit::LoadParticle(*app, "Heal");
    desc.particleTexture = p.texture;
    if (!p.id.empty()) desc.particle = p.desc;
    desc.lightColor      = Vector3(0.3f, 0.8f, 0.4f);
    desc.lifeTime        = kDurationSec;
    return desc;
}

} // namespace

//-----------------------------------------------------------------------------
HealEffect::HealEffect(toy::Application* app, const Vector3& center)
    : mBody(app, MakeHealDesc(app))
{
    Place(center);
    mBody.SetVisible(true);
}

//-----------------------------------------------------------------------------
void HealEffect::Update(const Vector3& center)
{
    Place(center);
}

//-----------------------------------------------------------------------------
void HealEffect::Place(const Vector3& center)
{
    // Projectile の経過時間を使い、寿命と螺旋の進み方を揃える。
    // 中心だけを毎回足元に合わせるため、移動中も同じ半径でプレイヤーを囲む。
    const float elapsed = mBody.GetElapsed();
    const float angle   = Math::ToRadians(kTurnDegSec * elapsed);
    mBody.SetPosition(center + Vector3(std::sin(angle) * kRadius,
                                       kStartHeight - kFallSpeed * elapsed,
                                       std::cos(angle) * kRadius));
}

} // namespace onitaiji
