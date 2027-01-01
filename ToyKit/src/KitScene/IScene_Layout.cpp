#include "KitScene/IScene.h"
#include "Audio/SoundComponent.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "Utils/Log.h"
#include "Layout/PlaceRegistered.h"
#include "Layout/SceneLayoutValidation.h"
#include <stdexcept>
#include <set>
#include "Asset/AssetManager.h"
#include "KitWorld/Prefab/Prefab.h"
#include "Physics/PhysWorld.h"
#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include <algorithm>
#include <filesystem>

namespace toy::kit {

void IScene::BindInstance(const PlacementDesc& item, ActorHandle actor, TargetHandle prefab)
{
    mPreviewTargets[&item.position] = {actor, prefab};
    if (!item.targetId.empty())
    {
        mPlaced[item.targetId] = {actor, prefab};
    }
}

TargetHandle IScene::PlacedPrefab(const std::string& id) const
{
    const auto it = mPlaced.find(id);
    return it == mPlaced.end() ? TargetHandle{} : it->second.prefab;
}

ActorHandle IScene::PlacedActor(const std::string& id) const
{
    const auto it = mPlaced.find(id);
    return it == mPlaced.end() ? ActorHandle{} : it->second.actor;
}

bool IScene::SetPlacementSoundEnabled(const std::string& id, bool enabled)
{
    auto* actor = PlacedActor(id).Resolve();
    auto* sound = actor ? actor->GetComponent<SoundComponent>() : nullptr;
    if (!sound)
    {
        return false;
    }
    if (!enabled)
    {
        sound->Stop();
    }
    else if (!sound->IsPlaying())
    {
        sound->Play();
    }
    return true;
}

bool IScene::SetPlacementActive(const std::string& id, bool active)
{
    auto* actor = PlacedActor(id).Resolve();
    auto* mesh = actor ? actor->GetComponent<MeshComponent>() : nullptr;
    auto* collider = actor ? actor->GetComponent<ColliderComponent>() : nullptr;
    if (!mesh || !collider)
    {
        return false;
    }
    mesh->SetVisible(active);
    collider->SetEnabled(active);
    return true;
}

void IScene::BindPreview(const Vector3& position, Actor* actor)
{
    mPreviewTargets[&position] = {actor->GetHandle(), {}};
}

void IScene::BindPreview(const Vector3& position, Prefab* prefab)
{
    mPreviewTargets[&position] = {{}, prefab->GetTargetHandle()};
}

IScene::PreviewTransform IScene::PreviewTarget::get() const
{
    if (auto* a = actor.Resolve())
    {
        return {a->GetPosition(), a->GetRotation(), a->GetScale()};
    }
    if (auto* p = prefab.Resolve())
    {
        return {p->GetPosition(), p->GetRotation(), p->GetScale()};
    }
    return {};
}

void IScene::PreviewTarget::set(const PreviewTransform& t) const
{
    auto apply = [&](auto& object) {
        object.SetPosition(t.position);
        object.SetRotation(t.rotation);
        object.SetScale(t.scale);
    };
    if (auto* a = actor.Resolve())
    {
        apply(*a);
        a->ComputeWorldTransform();
    }
    else if (auto* p = prefab.Resolve())
    {
        apply(*p);
    }
}

bool IScene::SnapToTop(Vector3& position, const Vector3* source) const
{
    auto* target = source ? FindPreviewTarget(*source) : nullptr;
    auto* actor = target ? target->actor.Resolve() : nullptr;
    GroundHit hit;
    if (!mApp->GetPhysWorld()->Ground().HighestAt(position, hit, actor))
    {
        return false;
    }
    position.y = hit.y;
    // 中心が原点の箱も底面で接地させる。キャラクターの原点は足元。
    if (const auto* layout = GetSceneLayoutDesc(); actor && layout)
    {
        for (const auto& item : layout->staticObjects)
        {
            if (&item.position != source)
            {
                continue;
            }
            if (auto* collider = actor->GetComponent<ColliderComponent>())
            {
                actor->ComputeWorldTransform();
                position.y += actor->GetPosition().y - collider->GetBoundingVolume()->GetWorldAABB().min.y;
            }
            break;
        }
    }
    return true;
}

void IScene::SetLayout(SceneLayoutDesc layout)
{
    mDefinitions.layoutError.clear();
    std::string location;
    try
    {
        detail::ValidateSceneLayout(layout, location);
        mDefinitions.layout = std::move(layout);
    }
    catch (const std::invalid_argument& e)
    {
        mDefinitions.layout.reset();
        mDefinitions.layoutError = location + ": " + e.what();
    }
}

void IScene::PrepareDraftTerrains(const SceneLayoutDesc& draft)
{
    const auto& resolver = *mResolver;
    for (const auto& ground : draft.grounds)
    {
        if (!ground.terrain.empty() && !mReferences.terrains.contains(ground.terrain))
        {
            resolver.Terrains({&ground, 1}, mReferences.terrains);
        }
    }
}

void IScene::ApplyLayout(const SceneTerrains& terrains)
{
    auto* layout = &mDefinitions.layout.value();
    mStage.ApplyLayout(*layout, terrains);
    // 固定位置の床を先に構築し、自動配置の小物は配列順に積み上げる。
    for (bool onTop : {false, true})
    {
        for (auto& item : layout->staticObjects)
        {
            if (item.onTop != onTop)
            {
                continue;
            }
            if (onTop)
            {
                SnapToTop(item.position);
            }
            // 追従カメラは対象のアニメーション更新後に撮影できるよう、キャラクターの後に生成する。
            if (IsMountedCapture(item.type))
            {
                continue;
            }
            detail::PlaceRegistered(std::span(&item, 1), mStaticFactories);
            auto* target = FindPreviewTarget(item.position);
            auto* actor = target ? target->actor.Resolve() : nullptr;
            if (!actor)
            {
                continue;
            }
            actor->ComputeWorldTransform();
            if (onTop && SnapToTop(item.position, &item.position))
            {
                auto transform = target->get();
                transform.position = item.position;
                target->set(transform);
            }
        }
    }
    auto resolve = [this](PlacementDesc& item) {
        if (item.onTop)
        {
            SnapToTop(item.position);
        }
    };
    if (layout->player)
    {
        resolve(*layout->player);
    }
    for (auto& item : layout->npcs)
    {
        resolve(item);
    }
    for (auto& item : layout->companions)
    {
        resolve(item);
    }
    for (auto& item : layout->particles)
    {
        resolve(item);
    }
    detail::PlaceRegistered(layout->particles, mParticleFactories);
}

} // namespace toy::kit
