#include "KitLight/LocalLightRuntime.h"
#include "KitObject/StaticObject.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Physics/ColliderComponent.h"
#include "Physics/GravityComponent.h"

namespace toy::kit {

//-----------------------------------------------------------------------------
StaticObject::StaticObject(toy::Application* app, const StaticObjectDesc& desc)
    : Prefab(app)
{
    const auto [meshMount, meshRelative] = GetApp()->GetAssetManager()->SplitPath(desc.model);
    auto mesh = GetApp()->GetAssetManager()->GetMesh(meshMount, meshRelative);

    mMesh = GetActor()->CreateComponent<toy::MeshComponent>();
    mMesh->SetMesh(mesh);
    mMesh->SetToonRender(desc.toonRender);
    mMesh->SetLocalScale(desc.meshScale);

    GetActor()->SetScale(desc.actorScale);
    for (const auto& light : desc.lights) ApplyLocalLight(*GetActor(), light);

    mCollider = GetActor()->CreateComponent<toy::ColliderComponent>();
    // 表示用の meshScale を判定箱にも反映する場合は、設定済みの MeshComponent から寸法を求める。
    if (desc.colliderFromMeshComponent)
    {
        mCollider->GetBoundingVolume()->ComputeFromMeshComponent(mMesh);
    }
    else
    {
        mCollider->GetBoundingVolume()->ComputeBoundingVolume(mesh->GetVertexArray());
    }

    const bool hasOffset = (desc.colliderOffset.x != 0.0f || desc.colliderOffset.y != 0.0f || desc.colliderOffset.z != 0.0f);
    const bool hasScale  = (desc.colliderScale.x  != 1.0f || desc.colliderScale.y  != 1.0f || desc.colliderScale.z  != 1.0f);
    if (hasOffset || hasScale)
    {
        mCollider->GetBoundingVolume()->AdjustBoundingBox(desc.colliderOffset, desc.colliderScale);
    }

    mCollider->SetFlags(desc.colliderFlags);
    mCollider->SetEnabled(true);
    TrackCollider(mCollider);

    if (desc.useGravity)
    {
        auto* gravity = GetActor()->CreateComponent<toy::GravityComponent>();
        TrackGravity(gravity);
    }
}

//=============================================================================
// 表示と衝突判定の切り替え
//=============================================================================
void StaticObject::SetVisible(bool visible)
{
    if (mMesh)
    {
        mMesh->SetVisible(visible);
    }
}

void StaticObject::SetCollisionEnabled(bool enabled)
{
    if (mCollider)
    {
        mCollider->SetEnabled(enabled);
    }
}

} // namespace toy::kit
