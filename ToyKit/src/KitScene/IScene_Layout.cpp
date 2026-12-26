#include "KitScene/IScene.h"
#include "KitCore/DefinitionPaths.h"
#include "KitTerrain/TerrainJson.h"
#include "Utils/Log.h"
#include "PlaceRegistered.h"
#include "SceneLayoutValidation.h"
#include <stdexcept>
#include "Asset/AssetManager.h"
#include "KitPrefab/Prefab.h"
#include "Physics/PhysWorld.h"
#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include <algorithm>
#include <filesystem>

namespace toy::kit {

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
    mLayoutError.clear();
    std::string location;
    try
    {
        detail::ValidateSceneLayout(layout, location);
        mLayout = std::move(layout);
    }
    catch (const std::invalid_argument& e)
    {
        mLayout.reset();
        mLayoutError = location + ": " + e.what();
    }
}

void IScene::ReadLayout(const std::string& dir)
{
    const auto path = DefinitionPaths(*mApp->GetAssetManager()).Resolve(dir + DefinitionPaths::LayoutFile);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec)
    {
        // 初回保存まではファイルを作らない。
        mLayout.emplace();
        mLayoutDocument = SceneLayoutDocument{.path = path.string(), .isNew = true};
    }
    else if (auto document = LoadSceneLayout(path.string(), &mLayoutError))
    {
        mLayout = document->desc;
        mLayoutDocument = std::move(*document);
    }
    else
    {
        mLayoutPath = path.string();
    }
}

namespace {
SceneTerrains ResolveTerrains(const DefinitionPaths& paths, std::span<const GroundDesc> grounds)
{
    SceneTerrains result;
    for (const auto& ground : grounds)
    {
        const auto& key = ground.terrain;
        if (key.empty() || result.contains(key)) continue;
        try { result.emplace(key, ReadTerrain(paths.Resolve(key))); }
        catch (const std::exception& ex) { LogError("Terrain %s: %s", key.c_str(), ex.what()); }
    }
    return result;
}
}

std::optional<PlayArea> IScene::PlaceGround(const GroundDesc& desc)
{
    const DefinitionPaths paths(*mApp->GetAssetManager());
    return mStage.PlaceGround(desc, ResolveTerrains(paths, {&desc, 1}));
}

void IScene::ApplyLayout()
{
    auto* layout = &mLayout.value();
    const DefinitionPaths paths(*mApp->GetAssetManager());
    mStage.ApplyLayout(*layout, ResolveTerrains(paths, layout->grounds));
    if (!layout->staticObjects.empty()) RefreshStaticObjects();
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
