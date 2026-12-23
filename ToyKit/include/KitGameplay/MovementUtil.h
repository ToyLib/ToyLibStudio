#pragma once

#include "Utils/MathUtil.h"
#include <cmath>

namespace toy::kit {

class Prefab;

inline bool NearXZ(const Vector3& a, const Vector3& b, float radius)
{
    const auto d = a - b;
    return radius >= 0 && std::isfinite(radius) && d.x*d.x + d.z*d.z <= radius*radius;
}

//=============================================================================
// MovementUtil
//  行動間で共有する XZ 平面上の方向・距離・移動の計算。
//  AgentMoveComponent を持つキャラクターは、コンポーネントに旋回と移動を委譲する。高さの調整や障害物の回避は行わない。
//=============================================================================

// XZ平面でランダムな単位方向ベクトルを1つ選ぶ（Random Walk/Run 用）
Vector3 PickRandomDirectionXZ();

// 対象から離れる水平単位ベクトル。ほぼ同じ位置なら Vector3::UnitZ を返す。
Vector3 DirectionAwayFromPointXZ(const Prefab& body, const Vector3& targetPos);

// 対象へ向かう水平単位ベクトル。ほぼ同じ位置なら Vector3::UnitZ を返す。
Vector3 DirectionTowardPointXZ(const Prefab& body, const Vector3& targetPos);

// 指定方向（XZ）を向く。正規化は不要
void FaceDirectionXZ(Prefab& body, const Vector3& directionXZ);

// XZ 平面で指定量だけ移動する。
void MoveByXZ(Prefab& body, const Vector3& displacement);

// directionXZ に speed * dt を掛けて加算する。水平方向に一定速度で進めるには、
// Y が 0 の単位ベクトルを渡す。関数内では正規化しない。
void MoveInDirectionXZ(Prefab& body, const Vector3& directionXZ, float speed, float dt);

// 対象に背を向けて逃げる。旋回途中でまだ走り出せない場合は false。
bool FleeFromPointXZ(Prefab& body, const Vector3& targetPos, float speed, float dt);

// body と targetPos の XZ 距離
float GetDistanceXZ(const Prefab& body, const Vector3& targetPos);

// XZ 平面で目標の方を向く。水平距離が 0.1 未満なら現在の向きを保つ。
// FaceDirectionXZ(DirectionTowardPointXZ(...)) と同じ規約
// （GetForward() がそのまま targetPos の方向を向く。モデルの見た目補正は
// 各キャラの Desc の yawOffsetDeg で行う前提）。
void FaceTowardPointXZ(Prefab& body, const Vector3& targetPos);

// 移動前の距離が stopRange 未満なら停止する。移動量は残りの距離で制限しない。
void MoveTowardPointXZ(Prefab& body, const Vector3& targetPos, float speed, float dt, float stopRange = 0.0f);

} // namespace toy::kit
