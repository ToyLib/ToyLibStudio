#pragma once

#include "ToyLib.h"
#include "KitCharacter/Character.h"

namespace onitaiji {

inline bool ClearAttackPath(toy::Application& app, const toy::kit::Character& body,
                            const Vector3& start, const Vector3& end)
{
    Vector3 point, normal;
    return !app.GetPhysWorld()->Queries().CastWall(start, end, {.anyOf = toy::C_WALL, .noneOf = toy::C_BODY},
                                                  body.GetActorHandle().Resolve(), .707f, point, normal);
}

} // namespace onitaiji
