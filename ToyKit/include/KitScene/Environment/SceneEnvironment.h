#pragma once

#include "KitScene/Environment/EnvironmentPresetCache.h"
#include "KitScene/Environment/EnvironmentRuntime.h"

namespace toy::kit {

class SceneEnvironment
{
public:
    SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                     std::shared_ptr<const ParticleCatalog> catalog);
    SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                     std::shared_ptr<const ParticleCatalog> catalog, const EnvironmentDesc& settings);

    EnvironmentRuntime& Runtime() { return mRuntime; }
    const EnvironmentRuntime& Runtime() const { return mRuntime; }
    bool IsCodeDefined() const { return mCodeDefined; }
    const std::string& PresetID() const { return mPresets.PresetID(); }
    bool SwitchPreset(const std::string& id, float duration = 0.f);
    void Reset();
    void ApplyParticleSettings();

private:
    friend class EnvironmentEditing;
    friend class IScene;
    void ReplaceParticleCatalog(std::shared_ptr<const ParticleCatalog> catalog);
    EnvironmentRuntime mRuntime;
    EnvironmentPresetCache mPresets;
    bool mCodeDefined{};
};

} // namespace toy::kit
