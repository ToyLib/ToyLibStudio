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
#include "KitObject/ObjectPlacement.h"
#include "KitObject/SceneCaptureData.h"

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
    auto definition = LoadParticle(DefinitionPaths(*mApp->GetAssetManager()), type);
    if (definition.id.empty())
    {
        return nullptr;
    }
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
    PlaceParticle(*actor, std::move(definition), position, scale);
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

SceneCaptureData& IScene::RegisterSceneCapture(const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid capture ID: " + id);
    }
    if (auto it = mCapturePresets.find(id); it != mCapturePresets.end())
    {
        return it->second;
    }

    auto& assets = *mApp->GetAssetManager();
    const DefinitionPaths paths(assets);
    auto file = paths.Resolve(DefinitionPaths::Capture(id));
    if (!std::filesystem::exists(file))
    {
        file = paths.Resolve(DefinitionPaths::StandardCapture(id));
    }
    if (!std::filesystem::exists(file))
    {
        throw std::runtime_error("Missing capture preset: " + id);
    }

    const auto type = "Capture/" + id;
    if (mStaticFactories.contains(type))
    {
        throw std::invalid_argument("Duplicate static type: " + type);
    }
    auto& data = mCapturePresets.emplace(id, ReadCapture(file)).first->second;
    RegisterStaticObject(type, [this, id](const PlacementDesc& item) {
        auto instance = mCapturePresets.at(id);
        instance.surface = item.worldSurface.value_or(instance.surface);
        auto* actor = CreateActor<Actor>();
        actor->SetPosition(item.position);
        actor->SetScale(item.scale.value_or(1.f));
        auto rotation = item.rotation;
        if (instance.mode == CaptureMode::Water)
        {
            rotation = Quaternion::Concatenate(Quaternion(Vector3::UnitX, Math::ToRadians(90.f)), rotation);
        }
        actor->SetRotation(rotation);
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
    mParticleFactories.clear();
    for (const auto& id : ListParticleIds(DefinitionPaths(*mApp->GetAssetManager())))
    {
        mParticleFactories.emplace(id, [this](const PlacementDesc& item) {
            auto definition = LoadParticle(DefinitionPaths(*mApp->GetAssetManager()), item.type);
            if (definition.id.empty())
            {
                return;
            }
            // 単発エフェクトの再生後も、レイアウトから参照される Actor を残す。
            auto* actor = CreateActor<Actor>();
            PlaceParticle(*actor, std::move(definition), item.position, item.scale.value_or(1));
            BindPreview(item.position, actor);
        });
    }
    for (const auto& path : mStudioObjects)
    {
        mStaticFactories.erase(path);
    }
    mStudioObjects.clear();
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
            RegisterStaticObject(type, [this, object](const PlacementDesc& item) {
                auto* actor = CreateActor<toy::Actor>();
                PlaceObject(*actor, object, item);
                BindPreview(item.position, actor);
            });
            mStudioObjects.push_back(type);
        }
        catch (const std::exception& e)
        {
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
