#include "KitGameplay/MovementUtil.h"
#include "KitCharacter/Character.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace toy::kit {

//-----------------------------------------------------------------------------
Vector3 PickRandomDirectionXZ()
{
    const float angle = (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX))
                       * 2.0f * 3.14159265f;
    return Vector3(sinf(angle), 0.0f, cosf(angle));
}

//-----------------------------------------------------------------------------
Vector3 DirectionAwayFromPointXZ(const Prefab& body, const Vector3& targetPos)
{
    const Vector3& self = body.GetPosition();
    const float dx = self.x - targetPos.x;
    const float dz = self.z - targetPos.z;
    const float lenSq = dx * dx + dz * dz;
    if (lenSq < 1.0e-6f)
    {
        return Vector3::UnitZ; // 距離ゼロで方向が定まらない場合の既定値
    }

    const float invLen = 1.0f / sqrtf(lenSq);
    return Vector3(dx * invLen, 0.0f, dz * invLen);
}

//-----------------------------------------------------------------------------
Vector3 DirectionTowardPointXZ(const Prefab& body, const Vector3& targetPos)
{
    const Vector3& self = body.GetPosition();
    const float dx = targetPos.x - self.x;
    const float dz = targetPos.z - self.z;
    const float lenSq = dx * dx + dz * dz;
    if (lenSq < 1.0e-6f)
    {
        return Vector3::UnitZ; // 距離ゼロで方向が定まらない場合の既定値
    }

    const float invLen = 1.0f / sqrtf(lenSq);
    return Vector3(dx * invLen, 0.0f, dz * invLen);
}

//-----------------------------------------------------------------------------
void FaceDirectionXZ(Prefab& body, const Vector3& directionXZ)
{
    const float angle = atan2f(directionXZ.x, directionXZ.z);
    const Quaternion rotation(Vector3::UnitY, angle);
    if (auto* actor = dynamic_cast<Character*>(&body); actor && actor->GetAgentMove())
    {
        actor->GetAgentMove()->TurnTo(rotation, actor->GetTurnSpeedDegPerSec());
        return;
    }
    body.SetRotation(rotation);
}

//-----------------------------------------------------------------------------
void MoveByXZ(Prefab& body, const Vector3& displacement)
{
    const Vector3 step(displacement.x, 0, displacement.z);
    if (auto* actor = dynamic_cast<Character*>(&body); actor && actor->GetAgentMove())
    {
        actor->GetAgentMove()->MoveBy(step);
        return;
    }
    body.SetPosition(body.GetPosition() + step);
}

//-----------------------------------------------------------------------------
void MoveInDirectionXZ(Prefab& body, const Vector3& directionXZ, float speed, float dt)
{
    const auto velocity = directionXZ * speed;
    if (auto* actor = dynamic_cast<Character*>(&body); actor && actor->GetAgentMove())
    {
        actor->GetAgentMove()->Move(velocity, dt);
        return;
    }
    body.SetPosition(body.GetPosition() + velocity * dt);
}

//-----------------------------------------------------------------------------
bool FleeFromPointXZ(Prefab& body, const Vector3& targetPos, float speed, float dt)
{
    const auto direction = DirectionAwayFromPointXZ(body, targetPos);
    FaceDirectionXZ(body, direction);
    // 後ろ向きに滑らないよう、逃走方向とのずれが60度以内で走り出す。
    if (Vector3::Dot(body.GetForward(), direction) < .5f)
    {
        return false;
    }
    MoveInDirectionXZ(body, direction, speed, dt);
    return true;
}

//-----------------------------------------------------------------------------
float GetDistanceXZ(const Prefab& body, const Vector3& targetPos)
{
    const Vector3& self = body.GetPosition();
    const float dx = targetPos.x - self.x;
    const float dz = targetPos.z - self.z;
    return sqrtf(dx * dx + dz * dz);
}

//-----------------------------------------------------------------------------
void FaceTowardPointXZ(Prefab& body, const Vector3& targetPos)
{
    const Vector3& self = body.GetPosition();
    const float dx = targetPos.x - self.x;
    const float dz = targetPos.z - self.z;
    if (dx * dx + dz * dz < 0.01f)
    {
        return;
    }

    // GetForward() が対象を向くようにする。モデル固有の向きは yawOffsetDeg で補正する。
    FaceDirectionXZ(body, Vector3(dx, 0, dz));
}

//-----------------------------------------------------------------------------
void MoveTowardPointXZ(Prefab& body, const Vector3& targetPos, float speed, float dt, float stopRange)
{
    const Vector3& self = body.GetPosition();
    const float dx   = targetPos.x - self.x;
    const float dz   = targetPos.z - self.z;
    const float dist = sqrtf(dx * dx + dz * dz);

    if (dist < 1.0e-4f)
    {
        return; // ゼロ割回避
    }
    if (dist <= stopRange || speed <= 0 || dt <= 0)
    {
        return;
    }

    MoveInDirectionXZ(body, Vector3(dx / dist, 0, dz / dist), speed, std::min(dt, (dist - stopRange) / speed));
}

} // namespace toy::kit
