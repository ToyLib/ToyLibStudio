#include "KitObject/ObjectJson.h"
#include "Engine/Core/Application.h"
#include "KitParticle/ParticleRuntime.h"
#include "KitParticle/ParticleJson.h"
#include "KitStudio/AssetReferences.h"
#include "KitCore/ProjectPaths.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitCore/DefinitionPaths.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitObject/ObjectRuntime.h"
#include "KitObject/SceneCaptureJson.h"
#include "KitObject/SceneCaptureRuntime.h"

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

SceneCaptureDesc& IScene::RegisterSceneCapture(const std::string& id)
{
    if (auto it = mCapturePresets.find(id); it != mCapturePresets.end())
        return it->second;

    return RegisterSceneCapture(LoadCapture(DefinitionPaths(*mApp->GetAssetManager()), id));
}

SceneCaptureDesc& IScene::RegisterSceneCapture(SceneCaptureDesc desc)
{
    desc.Validate();
    const auto id = desc.id;
    const auto type = "Capture/" + id;
    if (mStaticFactories.contains(type))
    {
        throw std::invalid_argument("Duplicate static type: " + type);
    }
    auto& data = mCapturePresets.emplace(id, std::move(desc)).first->second;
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
        BindPreview(item.position, actor);
    });
    return data;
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

void IScene::RefreshStudioObjects()
{
    RefreshParticles();
    if (mEnvironment) mEnvironment->ReloadParticles();
    RefreshStaticObjects();
}

void IScene::RefreshParticles()
{
    mReferences.particles.clear();
    *mParticles = ReadParticleCatalog(DefinitionPaths(*mApp->GetAssetManager()),
        [this](const auto& id, const auto& file, const auto& error) {
            mReferences.particles[id] = {file, {}, error};
        });
    mParticleFactories.clear();
    for (const auto& [id, definition] : *mParticles)
    {
        mReferences.particles[id] = {{}, {definition.texture}, {}};
        mParticleFactories.emplace(id, [this, id](const PlacementDesc& item) {
            // 単発エフェクトの再生後も、レイアウトから参照される Actor を残す。
            auto* actor = CreateActor<Actor>();
            PlaceParticle(*actor, mParticles->at(id), item.position, item.scale.value_or(1));
            BindPreview(item.position, actor);
        });
    }
}

void IScene::RefreshStaticObjects()
{
    for (const auto& path : mStudioObjects)
    {
        mStaticFactories.erase(path);
    }
    mStudioObjects.clear();
    mReferences.objects.clear();
    const DefinitionPaths paths(*mApp->GetAssetManager());
    if (!paths.Enabled())
    {
        return;
    }

    const DefinitionFiles objects(paths, DefinitionPaths::Objects);
    for (const auto& [id, file] : objects.Entries())
    {
        try
        {
            auto object = ReadObject(paths.Resolve(objects.Require(id)));
            const auto type = "Object/" + object.id;
            if (mStaticFactories.contains(type))
            {
                continue;
            }
            auto resolved = ResolveObject(*mParticles, std::move(object));
            const auto& desc = resolved.desc;
            auto& entry = mReferences.objects[id];
            entry = {file, {desc.model, desc.texture, desc.sound}, {}};
            for (const auto& [name, particle] : resolved.particles)
                entry.assets.push_back(particle.texture);
            RegisterStaticObject(type, [this, asset = std::move(resolved)](const PlacementDesc& item) {
                auto* actor = CreateActor<toy::Actor>();
                PlaceObject(*actor, asset, item);
                BindPreview(item.position, actor);
            });
            mStudioObjects.push_back(type);
        }
        catch (const std::exception& e)
        {
            mReferences.objects[id] = {file, {}, e.what()};
            toy::LogError("%s: %s", file.c_str(), e.what());
        }
    }
    for (const auto& path : paths.Meshes(DefinitionPaths::Objects))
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
            BindPreview(item.position, actor);
        });
        mStudioObjects.push_back(path);
    }
}

} // namespace toy::kit
