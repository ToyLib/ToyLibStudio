#pragma once

#include "ToyKit.h"

namespace onitaiji {

//=============================================================================
// HealEffect
//  回復魔法の演出。緑の光が頭上から螺旋を描いて降りる使い切りの Game Logic
//  クラス。HP の回復は持ち主が行い、ここは見た目だけを担当する。
//  回収と破棄は持ち主が IsFinished() を見て行う。
//=============================================================================
class HealEffect
{
public:
    // 足元の座標を基準に、回復を表す光と粒子を頭上に生成する。
    HealEffect(toy::Application* app, const Vector3& center);

    // center: 螺旋の中心になる位置（持ち主の足元）。移動に追従する。
    void Update(const Vector3& center);

    // 終了時刻は光と粒子を管理する Projectile の寿命に合わせる。
    bool IsFinished() const { return mBody.IsExpired(); }

private:
    // 経過時間から螺旋上の位置を計算し、光源と粒子の発生位置を移す。
    void Place(const Vector3& center);

    toy::kit::Projectile mBody;
};

} // namespace onitaiji
