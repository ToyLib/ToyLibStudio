#pragma once

#include "ToyKit.h"

#include <memory>

namespace onitaiji {

//=============================================================================
// FireBall
//  プレイヤーの飛び道具。当たり判定付きの Projectile Prefab を内包する使い切りの
//  Game Logic クラス。単発と弾幕で同じ命中処理を使う。
//  命中するか壁に当たると小さく爆発し、その場でしばらく燃えて終わる（当たらなければ寿命切れで終わる）。
//  回収と破棄は持ち主が IsFinished() を見て行う。
//=============================================================================
class FireBall
{
public:
    // 同時に発射する全弾で粒子、寿命、攻撃判定を共有する。
    static toy::kit::ProjectileCreateInfo MakeCreateInfo(toy::Application& app, const toy::kit::ProjectileDesc& flight,
                                                        const toy::kit::Character& shooter, const toy::IntParameters& hit);

    // 対象のポインタを保持せず、生成時の個体 ID だけを記録する。
    FireBall(toy::Application* app, const Vector3& position, const Vector3& direction,
             const toy::ColliderComponent* homingTarget, const toy::kit::Character& shooter,
             const toy::kit::ProjectileAsset& flight, const toy::kit::ProjectileCreateInfo& info);

    toy::kit::Projectile& Body() { return mBody; }

    // lockedTarget: 持ち主が今ロックしている相手（無ければ nullptr）。
    // 発射時の相手と同じ間だけ追尾する。
    // キャラに命中したことを検出したフレームだけ true を返す。
    bool Update(float deltaTime, const toy::ColliderComponent* lockedTarget);

    // Update で命中を処理してから呼ぶ。飛行中と燃焼中で終了条件が異なる。
    bool IsFinished() const;

private:
    // 命中地点に爆発演出を生成する。命中パラメーターは飛行中の本体だけが通知する。
    void Explode();

    toy::Application*             mApp = nullptr;
    toy::kit::Projectile          mBody;
    std::unique_ptr<toy::kit::Projectile> mExplosion; // 命中した瞬間の爆発
    float mBurnRemaining   = 0.0f; // 命中後に燃え続ける時間
    bool  mBurning         = false;
};

} // namespace onitaiji
