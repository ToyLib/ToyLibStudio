#pragma once

#include "KitScene/SceneDefinitions.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/Audio/SceneAudioDocument.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitWorld/Terrain/TerrainDesc.h"
#include <functional>
#include <span>
#include "KitScene/Environment/EnvironmentDocument.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include "KitWorld/Object/ObjectAsset.h"
#include "KitWorld/Capture/SceneCaptureDesc.h"
#include "KitWorld/Particle/ParticleCatalog.h"
#include "KitCore/Project/ProjectDefaults.h"

namespace toy::kit {

struct ResolvedSceneCharacters
{
    character::CharacterCatalog catalog; // 演出用に手動登録と同名の定義も残す。
    character::CharacterCatalog players;
    std::map<std::string, std::string> automaticNames;
    std::map<std::string, runtime::CharacterTemplate> templates;
};

// 配置前に解決し、地形の高さデータは配置後に解放する。
struct SceneLayoutAssets
{
    std::map<std::string, TerrainDesc> terrains;
    std::vector<SceneCaptureDesc> captures;
};

struct SceneObjects
{
    std::map<std::string, ObjectAsset> objects;
    std::vector<std::string> meshes;
};

// 初期化フックの前後で同じマウント設定を使う。Actor の生成や Runtime の変更は行わない。
class SceneDefinitionResolver
{
public:
    const DefinitionPaths& Paths() const { return paths; }
    SceneDefinitionResolver(DefinitionPaths mounted, std::string sceneID);
    ProjectDefaults StandaloneDefaults(EventRegistry& events) const;
    ParticleCatalog Particles(SceneLayoutReferences& references) const;
    std::optional<EnvironmentDocument> Environment() const;
    std::vector<EnvironmentDocument> EnvironmentPresets() const;
    SceneAudioDocument Audio() const;
    ScenarioCatalog Scenarios() const;

    std::optional<SceneLayoutDocument> ResolveWorld(SceneDefinitions& definitions, const std::optional<SpawnDifficultyDesc>& code) const;
    ResolvedSceneCharacters Characters(std::shared_ptr<const ParticleCatalog> particles,
        SceneLayoutReferences& references, const std::map<std::string, CharacterDesc>& players,
        const std::function<bool(const std::string&)>& registered,
        const std::function<void(runtime::CharacterRegistry&)>& configure) const;
    SceneLayoutAssets LayoutAssets(const SceneLayoutDesc& layout, SceneLayoutReferences& references,
                                   const std::map<std::string, SceneCaptureDesc>& registered) const;
    std::map<std::string, TerrainDesc> Terrains(std::span<const GroundDesc> grounds, SceneLayoutReferences::Entries& entries) const;
    SceneObjects Objects(const ParticleCatalog& particles, SceneLayoutReferences& references,
                         const std::function<bool(const std::string&)>& registered) const;
    std::optional<PhaseDesc> Phases(std::optional<PhaseDesc> code, const SceneLayoutDesc* layout,
                                    const EventRegistry& events, const ScenarioResolver& scenarios) const;
    std::optional<HudLayoutDesc> Hud(const std::optional<HudLayoutDesc>& code, SceneDiagnostics& report) const;

private:
    DefinitionPaths paths;
    std::string id;
};

} // namespace toy::kit
