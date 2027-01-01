#pragma once
#include "Engine/Core/Actor.h"
#include "KitWorld/Prefab/Prefab.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "TestSupport.h"

namespace tests {

inline void CheckCharacterRendering(const toy::kit::Prefab& body, bool toon, float factor)
{
    auto* actor = body.GetActorHandle().Resolve();
    CHECK(actor);
    auto* mesh = actor->GetComponent<toy::SkeletalMeshComponent>();
    CHECK(mesh && mesh->GetToon() == toon);
    CHECK(mesh->GetContourFactor() == factor);
    CHECK(mesh->GetContourColor() == Vector3(.2f, .2f, .2f));
}

} // namespace tests
