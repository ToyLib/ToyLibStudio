#pragma once

#include "KitScene/EnvironmentPresetCache.h"
#include "KitScene/EnvironmentRuntime.h"

namespace toy::kit {

// シーンと編集画面の窓口。読み込みに成功したときだけ Runtime へ反映する。
class SceneEnvironment
{
public:
    SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                     std::shared_ptr<const ParticleCatalog> catalog, const std::string& sceneID);
    SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                     std::shared_ptr<const ParticleCatalog> catalog, const EnvironmentDesc& settings);

    SceneEnvironment(Application& app, ScenePostEffect* postEffect,
                     std::shared_ptr<const ParticleCatalog> catalog, EnvironmentDocument document);

    EnvironmentRuntime& Runtime() { return mRuntime; }
    const EnvironmentRuntime& Runtime() const { return mRuntime; }
    const EnvironmentDocument& Document() const { return mPresets.Document(); }
    bool IsCodeDefined() const { return mCodeDefined; }
    bool HasUnsavedChanges() const { return mRuntime.Settings() != Document().Settings(); }
    bool Open(const std::string& path);
    bool Reload();
    // 再生中はキャッシュ済みの定義だけを参照する。編集時の再読込とは分離する。
    bool SwitchPreset(const std::string& id);
    bool OpenPresetForEditing(const std::string& id);
    void Reset();
    void ReloadParticles();
    bool Save() { return !mCodeDefined && mPresets.Save(mRuntime.Settings()); }
    bool SaveAs(const std::string& relativePath, bool useAsCurrent = true)
    {
        return !mCodeDefined && mPresets.SaveAs(relativePath, mRuntime.Settings(), useAsCurrent);
    }
    bool CreatePreset(const std::string& id)
    {
        return !mCodeDefined && mPresets.Create(id, mRuntime.Settings());
    }

private:
    friend class IScene;
    void InstallPresets(const std::vector<EnvironmentDocument>& documents);
    EnvironmentRuntime mRuntime;
    EnvironmentPresetCache mPresets;
    bool mCodeDefined = false;
};

} // namespace toy::kit
