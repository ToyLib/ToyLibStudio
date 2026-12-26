#pragma once

#include "KitScene/EnvironmentDocument.h"
#include "KitScene/EnvironmentRuntime.h"

namespace toy::kit {

EnvironmentAsset ResolveEnvironment(const DefinitionPaths& paths, const EnvironmentDesc& desc);

// シーンと編集画面の窓口。読み込みに成功したときだけ Runtime へ反映する。
class SceneEnvironment
{
public:
    SceneEnvironment(Application& app, ScenePostEffect* postEffect, const std::string& sceneID);
    SceneEnvironment(Application& app, ScenePostEffect* postEffect, const EnvironmentDesc& settings);

    EnvironmentRuntime& Runtime() { return mRuntime; }
    const EnvironmentRuntime& Runtime() const { return mRuntime; }
    const EnvironmentDocument& Document() const { return mDocument; }
    bool IsCodeDefined() const { return mCodeDefined; }
    bool HasUnsavedChanges() const { return mRuntime.Settings() != mDocument.Settings(); }
    bool Open(const std::string& path);
    bool Reload();
    // 再生中は初期化時の定義だけを参照する。編集時の再読込とは分離する。
    bool SwitchPreset(const std::string& id);
    bool OpenPresetForEditing(const std::string& id);
    void Reset();
    void ReloadParticles();
    bool Save() { return !mCodeDefined && mDocument.Save(mRuntime.Settings()); }
    bool SaveAs(const std::string& relativePath, bool useAsCurrent = true)
    {
        return !mCodeDefined && mDocument.SaveAs(relativePath, mRuntime.Settings(), useAsCurrent);
    }
    bool CreatePreset(const std::string& id)
    {
        return !mCodeDefined && mDocument.CreatePreset(id, mRuntime.Settings());
    }

private:
    friend class IScene;
    void PreparePresets(const std::vector<std::string>& ids, const EnvironmentParticles& catalog);
    struct Preset
    {
        EnvironmentDocument::Snapshot document;
        EnvironmentParticles particles;
    };
    std::map<std::string, Preset> mPresets;
    const AssetManager& mAssets;
    EnvironmentRuntime mRuntime;
    EnvironmentDocument mDocument;
    bool mCodeDefined = false;
};

} // namespace toy::kit
