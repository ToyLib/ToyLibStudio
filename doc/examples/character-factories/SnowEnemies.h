#pragma once

#include "KitBehavior/Agent.h"
#include "KitCharacter/Character.h"

namespace onitaiji {

std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeDino(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target);
std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeOrc(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target);

} // namespace onitaiji
