#include "KitScene/SceneDefinitionResolver.h"
#include "Engine/Core/Application.h"
#include "KitParticle/ParticleRuntime.h"
#include "KitCore/ProjectPaths.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitObject/ObjectRuntime.h"
#include "KitObject/StaticObject.h"
#include "KitObject/SceneCaptureRuntime.h"
#include "Physics/PhysWorld.h"

namespace toy::kit {

namespace {
void PlaceParticle(Actor& actor, ParticleEffectDesc definition, Vector3 position, float scale)
{
    actor.SetActorID(definition.id);
    actor.SetPosition(position);
    actor.SetScale(scale);
    definition.desc.render.useActorScale = true;
    AttachParticle(actor, definition);
}
}

toy::Actor* IScene::PlayParticle(const std::string& type, const Vector3& position, float scale)
{
    const auto it = mParticles->find(type);
    if (it == mParticles->end())
    {
        return nullptr;
    }
    const auto& definition = it->second;
    const float life = definition.desc.emission.duration;
    Actor* actor;
    if (life > 0)
    {
        mTimedParticles.push_back({std::make_unique<StandaloneActor>(mApp), life + definition.desc.particle.lifetime});
        actor = mTimedParticles.back().actor.get();
    }
    else
    {
        actor = CreateActor<Actor>();
    }
    PlaceParticle(*actor, definition, position, scale);
    return actor;
}

void IScene::UpdateParticles(float deltaTime)
{
    std::erase_if(mTimedParticles, [deltaTime](TimedParticle& p) {
        p.actor->Tick(deltaTime);
        p.remaining -= deltaTime;
        return p.remaining <= 0;
    });
}

void IScene::RegisterSceneCapture(SceneCaptureDesc desc)
{
    desc.Validate();
    const auto id = desc.id;
    const auto type = "Capture/" + id;
    if (mStaticFactories.contains(type))
    {
        throw std::invalid_argument("Duplicate static type: " + type);
    }
    mCapturePresets.emplace(id, std::move(desc));
    RegisterStaticObject(type, [this, id](const PlacementDesc& item) {
        auto instance = mCapturePresets.at(id);
        instance.surface = item.worldSurface.value_or(instance.surface);
        auto* actor = CreateActor<Actor>();
        actor->SetPosition(item.position);
        actor->SetScale(item.scale.value_or(1.f));
        actor->SetRotation(item.rotation);
        AttachCapture(*actor, instance);
        if (!item.captureId.empty())
        {
            mCaptures.emplace(item.captureId, actor->GetHandle());
        }
        BindInstance(item, actor->GetHandle());
    });
}

bool IScene::IsMountedCapture(const std::string& type) const
{
    if (!type.starts_with("Capture/"))
    {
        return false;
    }
    auto it = mCapturePresets.find(type.substr(8));
    return it != mCapturePresets.end() && it->second.attachment.mode != CaptureMount::World;
}

void IScene::BindCaptureTargets()
{
    std::map<std::string, ActorHandle> targets;
    if (auto* player = mCharacters.Player())
    {
        targets["Player"] = player->GetActorHandle();
    }
    const auto* layout = GetSceneLayoutDesc();
    for (const auto* group : {&layout->staticObjects, &layout->npcs, &layout->companions})
    {
        for (const auto& item : *group)
        {
            if (item.targetId.empty())
            {
                continue;
            }
            if (auto* binding = FindPreviewTarget(item.position))
            {
                auto* body = binding->prefab.Resolve();
                targets[item.targetId] = body ? body->GetActorHandle() : binding->actor;
            }
        }
    }
    for (const auto& item : layout->staticObjects)
    {
        if (!IsMountedCapture(item.type))
        {
            continue;
        }
        mStaticFactories.at(item.type)(item);
        auto* binding = FindPreviewTarget(item.position);
        auto* actor = binding ? binding->actor.Resolve() : nullptr;
        auto* camera = actor ? actor->GetComponent<MountedCapture>() : nullptr;
        if (!camera || camera->attachment.mode == CaptureMount::World)
        {
            continue;
        }
        if (auto it = targets.find(item.captureTarget); it != targets.end())
        {
            camera->Bind(it->second);
        }
        else
        {
            toy::LogWarn("Missing target %s for %s", item.captureTarget.c_str(), item.type.c_str());
        }
    }
}

void IScene::BindParticles(std::shared_ptr<const ParticleCatalog> particles)
{
    mParticles = std::move(particles);
    if (mEnvironment)
    {
        mEnvironment->ReplaceParticleCatalog(mParticles);
    }
    mParticleFactories.clear();
    for (const auto& [id, definition] : *mParticles)
    {
        mParticleFactories.emplace(id, [this, id](const PlacementDesc& item) {
            // 単発エフェクトの再生後も、レイアウトから参照される Actor を残す。
            auto* actor = CreateActor<Actor>();
            PlaceParticle(*actor, mParticles->at(id), item.position, item.scale.value_or(1));
            BindPreview(item.position, actor);
        });
    }
}

SceneObjects IScene::ResolveObjects(const SceneDefinitionResolver& resolver, const ParticleCatalog& particles,
                                   SceneLayoutReferences& references) const
{
    return resolver.Objects(particles, references, [this](const auto& type) {
        return mStaticFactories.contains(type) && !mAutomaticObjects.contains(type);
    });
}

void IScene::ClearAutomaticObjects()
{
    for (const auto& type : mAutomaticObjects)
    {
        mStaticFactories.erase(type);
        mObjectInteractions.erase(type);
    }
    mAutomaticObjects.clear();
}

std::optional<Vector3> IScene::FindDropPosition(const Vector3& p, const Vector3& fallback) const
{
    auto& world = *mApp->GetPhysWorld();
    const auto& area = GetPlayArea();
    // 足元、周囲、出現地点の順で歩ける床を探す。キャラクターは床にしない。
    const Vector3 x(1.5f, 0, 0), z(0, 0, 1.5f);
    for (auto position : {p, p + x, p - x, p + z, p - z, fallback})
    {
        GroundHit hit;
        if ((area && (position.x < area->min.x || position.x > area->max.x ||
                      position.z < area->min.z || position.z > area->max.z)) ||
            !world.Ground().RayDown(position + Vector3(0, 2, 0), 12.f,
                                    {.allOf = C_GROUND, .noneOf = C_BODY}, hit) ||
            !world.Ground().IsWalkable(hit))
        {
            continue;
        }
        position.y = hit.y;
        if (!world.Queries().OverlapSphere(position + Vector3(0, .6f, 0), .4f,
                                           {.allOf = C_WALL, .noneOf = C_BODY}).empty())
        {
            continue;
        }
        return position;
    }
    return std::nullopt;
}

bool IScene::PlaceCollectible(PlacementDesc& item, const Vector3& fallback)
{
    if (item.targetId.empty() || mPlaced.contains(item.targetId) || mCollected.contains(item.targetId))
    {
        return false;
    }
    if (!mStaticFactories.contains(item.type) && mAutomaticObjects.empty() && mResolver)
    {
        InstallObjects(ResolveObjects(*mResolver, *mParticles, mReferences));
    }
    const auto spec = mObjectInteractions.find(item.type);
    const auto factory = mStaticFactories.find(item.type);
    if (spec == mObjectInteractions.end() || !spec->second.IsCollect() || factory == mStaticFactories.end())
    {
        return false;
    }
    if (const auto position = FindDropPosition(item.position, fallback))
    {
        item.position = *position;
        factory->second(item);
    }
    return mCollectibles.contains(item.targetId);
}

void IScene::PlaceDrops()
{
    if (mPendingDrops.empty() || mDropFailed)
    {
        return;
    }
    const auto& pools = GetSceneLayoutDesc()->dropPools;
    std::erase_if(mPendingDrops, [&](auto& entry)
    {
        const auto id = entry.first;
        auto& drop = mPendingDrops.at(id);
        if (drop.phase != mPhases.Current())
        {
            return true;
        }
        const auto pool = std::ranges::find(pools, drop.pool, &DropPoolDesc::id);
        auto key = "Drop_" + drop.pool + "_" + std::to_string(id);
        while (mPlaced.contains(key) || mCollected.contains(key))
        {
            key += "_";
        }
        auto& item = mDropPlacements[key];
        item.targetId = key;
        item.type = pool->object;
        item.position = drop.position;
        if (PlaceCollectible(item, drop.fallback))
        {
            mDropSources.emplace(key, drop.pool);
            ++mDropProgress.at(drop.pool).available;
            return true;
        }
        if (++drop.attempts >= 3)
        {
            toy::LogError("Cannot place required drop %s", key.c_str());
            mDropFailed = true;
        }
        return false;
    });
}

void IScene::BindCollectible(std::unique_ptr<Prefab> body, const PlacementDesc& item, const InteractionSpec& spec)
{
    if (!body || item.targetId.empty() || mCollected.contains(item.targetId))
    {
        return;
    }
    spec.Validate();
    auto& placed = mCollectibles[item.targetId];
    if (placed)
    {
        placed->Despawn();
    }
    placed = std::move(body);
    BindInstance(item, placed->GetActorHandle(), placed->GetTargetHandle());
    BindPlacement(*placed, item.targetId, spec, item.type, {item.type, placed->GetTargetHandle().InstanceId(), {}, item.targetId});
}

void IScene::RegisterStaticObject(std::string type, StaticObjectDesc desc)
{
    if (mStaticFactories.contains(type))
    {
        return;
    }
    if (desc.interaction)
    {
        desc.interaction->Validate();
        mObjectInteractions.emplace(type, *desc.interaction);
    }
    RegisterStaticObject(type, [this, desc = std::move(desc)](const PlacementDesc& item) {
        if (mCollected.contains(item.targetId))
        {
            return;
        }
        auto body = std::make_unique<StaticObject>(mApp, desc);
        body->SetPosition(item.position);
        body->SetRotation(item.rotation);
        if (item.scale)
        {
            body->SetScale(*item.scale);
        }
        if (desc.interaction)
        {
            BindCollectible(std::move(body), item, *desc.interaction);
        }
        else
        {
            BindInstance(item, body->GetActorHandle(), body->GetTargetHandle());
            mStaticBodies.push_back(std::move(body));
        }
    });
}

void IScene::PlaceStaticObject(const ObjectAsset& asset, const PlacementDesc& item)
{
    if (const auto& spec = asset.desc.interaction)
    {
        if (item.targetId.empty() || mCollected.contains(item.targetId))
        {
            return;
        }
        auto body = StaticObject::Place(mApp, asset, item);
        if (!body)
        {
            return;
        }
        BindCollectible(std::move(body), item, *spec);
    }
    else
    {
        auto* actor = CreateActor<toy::Actor>();
        if (!PlaceObject(*actor, asset, item))
        {
            return;
        }
        BindInstance(item, actor->GetHandle());
    }
    if (asset.desc.useSceneRendering)
    {
        auto& target = mPreviewTargets.at(&item.position);
        target.useSceneRendering = true;
        auto* actor = target.actor.Resolve();
        auto* mesh = actor ? actor->GetComponent<MeshComponent>() : nullptr;
        if (mesh)
        {
            mCharacters.DefaultRendering().Apply(*mesh);
        }
    }
}

void IScene::InstallObjects(SceneObjects definitions)
{
    ClearAutomaticObjects();
    for (auto& [type, resolved] : definitions.objects)
    {
        if (resolved.desc.interaction)
        {
            mObjectInteractions.emplace(type, *resolved.desc.interaction);
        }
        RegisterStaticObject(type, [this, asset = std::move(resolved)](const PlacementDesc& item) {
            PlaceStaticObject(asset, item);
        });
        mAutomaticObjects.insert(type);
    }
    for (const auto& path : definitions.meshes)
    {
        // 相対パスを配置 ID に使う。独自動作を登録済みならそちらを優先する。
        if (mStaticFactories.contains(path))
        {
            continue;
        }
        RegisterStaticObject(path, [this](const PlacementDesc& item) {
            const auto [meshMount, meshRelative] = mApp->GetAssetManager()->SplitPath(item.type);
            auto mesh = mApp->GetAssetManager()->GetMesh(meshMount, meshRelative);
            if (!mesh)
            {
                return;
            }
            auto* actor = CreateActor<toy::Actor>();
            actor->SetPosition(item.position);
            actor->SetRotation(item.rotation);
            actor->SetScale(item.scale.value_or(1.f));
            actor->CreateComponent<toy::MeshComponent>()->SetMesh(mesh);
            BindInstance(item, actor->GetHandle());
        });
        mAutomaticObjects.insert(path);
    }
}

} // namespace toy::kit
