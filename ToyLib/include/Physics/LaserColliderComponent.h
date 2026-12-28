#pragma once

#include "Physics/ColliderComponent.h"
#include "Asset/Geometry/Polygon.h"

namespace toy {

//------------------------------------------------------------------------------
// LaserColliderComponent
//------------------------------------------------------------------------------
// 所有する Actor の位置と前方から判定用のレイを作る。
// GetRay() の戻り値に長さは含まれないため、必要な場合は GetRayLength() を別に参照する。
//------------------------------------------------------------------------------
class LaserColliderComponent : public ColliderComponent
{
public:
    LaserColliderComponent(class Actor* a);
    
    // レーザー衝突判定用 Ray を返す
    Ray GetRay() const override;
    
    // レーザーの見た目／射程の長さ（実際の当たり判定は無限 Ray でもよい）
    void SetRayLength(float len) { mLength = len; }
    float GetRayLength() const { return mLength; }
    
private:
    // 描画や射程制限で使うレーザーの長さ
    float mLength{100.0f};
};

} // namespace toy
