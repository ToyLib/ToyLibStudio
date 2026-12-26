#pragma once

#include "KitScene/EnvironmentPresetCache.h"
#include "KitScene/EnvironmentRuntime.h"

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
    bool SwitchPreset(const std::string& id);
    void Reset();
    void ReloadParticles();

private:
    friend class EnvironmentEditing;
    EnvironmentRuntime mRuntime;
    EnvironmentPresetCache mPresets;
    bool mCodeDefined = false;
};

} // namespace toy::kit
