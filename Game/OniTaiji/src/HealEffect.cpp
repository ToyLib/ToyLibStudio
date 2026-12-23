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

// 回復演出に使う緑の光、粒子、表示時間を設定する。
toy::kit::ProjectileCreateInfo MakeHealInfo(toy::Application* app)
{
    toy::kit::ProjectileCreateInfo desc;
    const auto p = toy::kit::LoadParticle(*app, "Heal");
    if (!p.id.empty()) desc.effect.particle = p;
    desc.lifeTime        = kDurationSec;
    return desc;
}

} // namespace

//-----------------------------------------------------------------------------
// 生成直後から頭上に光が見えるよう、最初の更新を待たずに配置する。
HealEffect::HealEffect(toy::Application* app, const Vector3& center)
    : mBody(app, MakeHealInfo(app))
{
    Place(center);
    mBody.SetVisible(true);
}

//-----------------------------------------------------------------------------
// 回復対象の現在位置に螺旋の中心を合わせ直す。
void HealEffect::Update(const Vector3& center)
{
    Place(center);
}

//-----------------------------------------------------------------------------
// 回転角と降下量を同じ経過時間から求め、足元を基準に座標を決める。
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
