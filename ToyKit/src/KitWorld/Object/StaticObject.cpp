#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitWorld/Object/StaticObject.h"
#include "KitWorld/Object/ObjectRuntime.h"
#include "Graphics/Billboard/BillboardComponent.h"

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
    if (desc.interaction)
    {
        desc.interaction->Validate();
    }
    const auto [meshMount, meshRelative] = GetApp()->GetAssetManager()->SplitPath(desc.model);
    auto mesh = GetApp()->GetAssetManager()->GetMesh(meshMount, meshRelative);

    mMesh = GetActor()->CreateComponent<toy::MeshComponent>();
    mMesh->SetMesh(mesh);
    mMesh->SetToonRender(desc.toonRender);
    mMesh->SetLocalScale(desc.meshScale);

    GetActor()->SetScale(desc.actorScale);
    for (const auto& light : desc.lights)
    {
        ApplyLocalLight(*GetActor(), light);
    }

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
std::unique_ptr<StaticObject> StaticObject::Place(toy::Application* app, const ObjectAsset& asset,
                                                  const PlacementDesc& item)
{
    auto object = std::unique_ptr<StaticObject>(new StaticObject(app));
    auto* actor = object->GetActor();
    if (!PlaceObject(*actor, asset, item))
    {
        return {};
    }
    object->mMesh = actor->GetComponent<MeshComponent>();
    object->mCollider = actor->GetComponent<ColliderComponent>();
    if (object->mCollider)
    {
        object->TrackCollider(object->mCollider);
    }
    if (auto* gravity = actor->GetComponent<GravityComponent>())
    {
        object->TrackGravity(gravity);
    }
    return object;
}

void StaticObject::ConnectSceneSlot(EventBus& bus, const SceneSlotDesc& desc, Slot handler)
{
    if (!handler)
    {
        throw std::invalid_argument("Empty static object slot");
    }
    const auto handle = GetTargetHandle();
    mSlots.push_back(bus.ConnectSceneSlot(handle.InstanceId(), desc,
        [handle, handler = std::move(handler)](const Event& event) {
            if (auto* body = handle.Resolve(); body && body->IsActive())
            {
                handler(event);
            }
        }));
}

void StaticObject::SetVisible(bool visible)
{
    if (auto* board = GetActor()->GetComponent<BillboardComponent>())
    {
        board->SetVisible(visible);
    }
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
