#pragma once

#include "ToyLib.h"
#include "KitCharacter/Character.h"

namespace toy::kit {

inline bool ClearAttackPath(toy::Application& app, const Character& body,
                            const Vector3& start, const Vector3& end)
{
    Vector3 point, normal;
    const auto& world = *app.GetPhysWorld();
    return !world.Terrain().CastSegment(start, end, point) &&
           !world.Queries().CastWall(start, end, {.anyOf = toy::C_WALL, .noneOf = toy::C_BODY},
                                                  body.GetActorHandle().Resolve(), .707f, point, normal);
}

// 発射位置から対象の中心に最も近い被弾部位までの射線を調べる。
bool ClearProjectilePath(Application& app, const Character& body, const Prefab& target, float height);
}
