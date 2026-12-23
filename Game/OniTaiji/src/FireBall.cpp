#include "FireBall.h"
#include "KitParticle/ParticleDefinition.h"

namespace onitaiji {

namespace {

constexpr float kBurnSec    = 0.6f;  // 命中後に燃え続ける時間
constexpr float kExplodeSec = 0.35f; // 爆発の長さ（kBurnSec より短くする）

// 着弾時の光と粒子を設定し、粒子の放出時間から爆発の寿命を決める。
toy::kit::ProjectileCreateInfo MakeExplosionInfo(toy::Application* app)
{
    toy::kit::ProjectileCreateInfo desc;
    const auto p = toy::kit::LoadParticle(*app, "Explosion");
    if (!p.id.empty()) desc.effect.particle = p;
    desc.lifeTime = p.desc.emission.duration > 0 ? p.desc.emission.duration : kExplodeSec;
    return desc;
}

} // namespace

toy::kit::ProjectileCreateInfo FireBall::MakeCreateInfo(toy::Application& app, const toy::kit::ProjectileDesc& flight,
                                                       const toy::kit::Character& shooter, const toy::IntParameters& hit)
{
    auto info = toy::kit::MakeProjectileCreateInfo(app, flight);
    info.colliderHalfSize = 0.5f;
    info.colliderFlags = toy::C_PLAYER_TEAM | toy::C_HITBOX;
    info.knockback = shooter.GetAttackKnockback();
    info.hitParameters = hit;
    return info;
}

//-----------------------------------------------------------------------------
// 発射者と発射位置を設定し、溜めから追尾飛行までの動きを開始する。
FireBall::FireBall(toy::Application* app, const Vector3& position, const Vector3& direction,
                   const toy::ColliderComponent* homingTarget, const toy::kit::Character& shooter,
                   const toy::kit::ProjectileAsset& flight, const toy::kit::ProjectileCreateInfo& info)
    : mApp(app)
    , mBody(app, info)
{
    mBody.SetShooter(shooter);
    mBody.SetPosition(position);
    mBody.SetVisible(true);
    // 溜めが終わるまで Projectile が衝突判定を止め、発射後に追尾を始める。
    mBody.StartMotion(direction, flight.desc.motion, homingTarget, toy::kit::MakeProjectileBehavior(flight));
}

//-----------------------------------------------------------------------------
// 飛行から燃焼への切り替えを管理し、キャラクターへの初回命中だけを通知する。
bool FireBall::Update(float deltaTime, const toy::ColliderComponent* lockedTarget)
{
    // 命中後も HasHit は真のまま。燃焼中の処理を先に済ませ、爆発や命中音を繰り返さない。
    if (mBurning)
    {
        mBurnRemaining -= deltaTime;
        if (mExplosion && mExplosion->IsExpired())
        {
            mExplosion.reset();
        }
        return false;
    }
    if (mBody.HasHit())
    {
        mBurning = true;
        mBurnRemaining = kBurnSec;
        Explode();
        // 壁でも爆発は見せるが、持ち主が命中音を鳴らすのはキャラクターに当たったときだけ。
        return mBody.HasHitCharacter();
    }

    mBody.UpdateMotion(deltaTime, lockedTarget);
    return false;
}

//-----------------------------------------------------------------------------
// 火球が当たった位置に爆発用の Projectile を重ねる。
void FireBall::Explode()
{
    mExplosion = std::make_unique<toy::kit::Projectile>(mApp, MakeExplosionInfo(mApp));
    mExplosion->SetPosition(mBody.GetPosition());
    mExplosion->SetVisible(true);
}

//-----------------------------------------------------------------------------
// 未命中なら飛行寿命、命中済みなら燃焼時間を基準に回収の可否を返す。
bool FireBall::IsFinished() const
{
    // 命中後は飛行の残り時間に関係なく、燃焼が終わるまでこのオブジェクトを残す。
    if (mBurning)
    {
        return mBurnRemaining <= 0.0f;
    }
    return !mBody.HasHit() && mBody.IsExpired();
}

} // namespace onitaiji
