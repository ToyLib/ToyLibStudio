#pragma once

#include "KitScene/SceneDefinitions.h"
#include "KitScene/SceneAudioDocument.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitTerrain/TerrainDesc.h"
#include <functional>
#include <span>
#include "KitScene/EnvironmentDocument.h"
#include "KitPhase/PhaseDesc.h"
#include "KitObject/ObjectAsset.h"
#include "KitObject/SceneCaptureDesc.h"
#include "KitParticle/ParticleCatalog.h"
#include "KitCore/ProjectDefaults.h"

namespace toy::kit {

struct SceneObjects
{
    std::map<std::string, ObjectAsset> objects;
    std::vector<std::string> meshes;
};

// 初期化フックの前後で同じマウント設定を使う。Actor の生成や Runtime の変更は行わない。
class SceneDefinitionResolver
{
public:
    SceneDefinitionResolver(const AssetManager& assets, std::string sceneID);
    ProjectDefaults StandaloneDefaults(EventRegistry& events) const;
    ParticleCatalog Particles(SceneLayoutReferences& references) const;
    std::optional<EnvironmentDocument> Environment() const;
    std::vector<EnvironmentDocument> EnvironmentPresets() const;
    SceneAudioDocument Audio() const;
    ScenarioCatalog Scenarios() const;

    void ResolveWorld(SceneDefinitions& definitions, const std::optional<SpawnDifficultyDesc>& code) const;
    SceneCaptureDesc Capture(const std::string& id) const;
    std::map<std::string, TerrainDesc> Terrains(std::span<const GroundDesc> grounds, SceneLayoutReferences::Entries& entries) const;
    SceneObjects Objects(const ParticleCatalog& particles, SceneLayoutReferences& references,
                         const std::function<bool(const std::string&)>& registered) const;
    std::optional<PhaseDesc> Phases(std::optional<PhaseDesc> code, const SceneLayoutDesc* layout,
                                    const EventRegistry& events, const ScenarioResolver& scenarios) const;
    std::optional<HudLayoutDesc> Hud(const std::optional<HudLayoutDesc>& code, SceneDiagnostics& report) const;

private:
    std::filesystem::path File(const char* name) const;
    const AssetManager& mAssets;
    DefinitionPaths paths;
    std::string id, directory;
};

} // namespace toy::kit
