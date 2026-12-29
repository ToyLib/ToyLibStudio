#include "Movement/MoveComponent.h"
#include "Engine/Core/Actor.h"
#include "Physics/GravityComponent.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include "Physics/ColliderComponent.h"

namespace toy {

//------------------------------------------------------------------------------
// コンストラクタ
//------------------------------------------------------------------------------
// ・各種速度を 0 で初期化
// ・mIsMovable は true（移動可能）で開始
MoveComponent::MoveComponent(class Actor* a, int updateOrder)
    : Component(a, updateOrder)
{
}

//------------------------------------------------------------------------------
// Update
//------------------------------------------------------------------------------
// ・毎フレーム、設定された速度に応じて Actor の回転・位置を更新する。
// ・ここでは「単純な移動」のみを担当し、壁判定付きの移動は
//   TryMoveWithRayCheck() 側に任せる想定。
//------------------------------------------------------------------------------
void MoveComponent::OnUpdate(float deltaTime)
{
    // 現在の回転を取得
    Quaternion rot = GetOwner()->GetRotation();

    // --- 回転（ヨー軸） ---
    // mAngularSpeed は「度/秒」を想定し、ここでラジアンに変換して使用。
    if (!Math::NearZero(mAngularSpeed))
    {
        float angle = Math::ToRadians(mAngularSpeed * deltaTime);
        Quaternion inc(Vector3::UnitY, angle);
        rot = Quaternion::Concatenate(rot, inc);
        GetOwner()->SetRotation(rot);
    }

    // --- 位置更新 ---
    Vector3 pos = GetOwner()->GetPosition();

    // 前後移動（ローカル前方向）
    if (!Math::NearZero(mForwardSpeed))
    {
        pos += GetOwner()->GetForward() * mForwardSpeed * deltaTime;
    }
    // 左右ストレイフ（ローカル右方向）
    if (!Math::NearZero(mRightSpeed))
    {
        pos += GetOwner()->GetRight() * mRightSpeed * deltaTime;
    }
    // 上下移動（ローカル上方向）
    if (!Math::NearZero(mVerticalSpeed))
    {
        pos += GetOwner()->GetUpward() * mVerticalSpeed * deltaTime;
    }

    GetOwner()->SetPosition(GravityComponent::LimitTerrainMove(*GetOwner(), pos));
}

//------------------------------------------------------------------------------
// Reset
//------------------------------------------------------------------------------
// ・すべての速度を 0 に戻す。
// ・「アニメ中は停止」「ダウン中は移動禁止」などの切り替え時に使用。
//------------------------------------------------------------------------------
void MoveComponent::Reset()
{
    mAngularSpeed  = 0.0f;
    mForwardSpeed  = 0.0f;
    mRightSpeed    = 0.0f;
    mVerticalSpeed = 0.0f;
}

//------------------------------------------------------------------------------
// TryMoveWithRayCheck
//------------------------------------------------------------------------------
// 速度から求めた移動先まで複数の高さでレイを飛ばし、最も近い停止位置に制限する。
// 戻り値は移動処理を受け付けたかを表す。実際の移動量は処理前後の位置から求める。
bool MoveComponent::TryMoveWithRayCheck(const Vector3& moveVec, float deltaTime)
{
    if (!GetOwner() || !mIsMovable)
    {
        return false;
    }

    Actor* owner = GetOwner();
    PhysWorld* phys = owner->GetApp()->GetPhysWorld();

    const Vector3 start = owner->GetPosition();
    const Vector3 goal  = start + moveVec * deltaTime;

    // ほぼ無移動なら終わり
    if ((goal - start).LengthSq() < Math::NearZeroEpsilon)
    {
        return true;
    }

    //========================================================
    // 低い壁や床際の障害物も検出できるよう、複数の高さからレイを飛ばす。
    //========================================================
    // 中央と足元で高さを分け、低い障害物も調べる。
    const float kRayLow  = 0.15f;  // 足元より少し上（床の側面を拾いすぎない程度）
    const float kRayMid  = 0.60f;  // 腰〜胸

    Vector3 bestStop = goal;
    bool hitAny = false;

    auto CastAtHeight = [&](float h, bool filterFloorLike) -> void
    {
        Vector3 s = start; s.y += h;
        Vector3 g = goal;  g.y += h;

        Vector3 stop, n;

        // 法線の向きにかかわらず、水平面からの傾きが約 45 度以内の面を壁判定から除く。
        constexpr float kCosFloorLike = 0.707f;

        const float cosFloorLike = filterFloorLike ? kCosFloorLike : 0.0f;

        if (phys->Queries().CastWall(s, g, {.anyOf = C_WALL}, /*ignoreActor*/owner,
                                     cosFloorLike, stop, n))
        {
            stop.y = goal.y;

            const float curDistSq = (bestStop - start).LengthSq();
            const float newDistSq = (stop    - start).LengthSq();
            if (!hitAny || newDistSq < curDistSq)
            {
                bestStop = stop;
            }
            hitAny = true;
        }
    };

    CastAtHeight(kRayMid, false);
    CastAtHeight(kRayLow, true); 
    owner->SetPosition(GravityComponent::LimitTerrainMove(*owner, hitAny ? bestStop : goal));

    //========================================================
    // レイだけでは検出できない形状の重なりを、移動後の衝突判定で補正する。
    phys->ResolveAfterMovement();

    return true;
}
} // namespace toy
