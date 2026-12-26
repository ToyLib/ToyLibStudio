#pragma once

#include "KitScene/EnvironmentDesc.h"
#include "KitCore/DefinitionPaths.h"

namespace toy::kit {

EnvironmentDesc ParseEnvironment(const std::string& json);
std::string EnvironmentJson(const EnvironmentDesc& desc);

// ファイルと競合検出用の原本だけを扱い、実行中の環境は変更しない。
class EnvironmentDocument
{
public:
    EnvironmentDocument(const AssetManager& assets, std::string sceneID, EnvironmentDesc initial);
    const EnvironmentDesc& Settings() const { return mCurrent.settings; }
    const std::string& Path() const { return mCurrent.path; }
    bool Open(const std::string& path);
    bool Reload();
    bool Save(const EnvironmentDesc& settings);
    bool SaveAs(const std::string& relativePath, const EnvironmentDesc& settings, bool useAsCurrent = true);
    // Default は既存の Environment.json。追加分は同じシーンの Environments/ に保存する。
    bool SupportsPresets() const { return !mSceneID.empty(); }
    const std::string& PresetID() const { return mPresetID; }
    std::vector<std::string> Presets() const;
    static std::vector<std::string> ListPresets(const DefinitionPaths& paths, const std::string& sceneID);
    bool CreatePreset(const std::string& id, const EnvironmentDesc& settings);
    bool OpenPresetForEditing(const std::string& id);

private:
    friend class SceneEnvironment;
    struct Snapshot
    {
        std::string path, source;
        EnvironmentDesc settings;
    };
    // 呼び出し元が列挙済みのプリセットだけを読み込む。
    bool LoadNamedPreset(const std::string& id);
    const AssetManager& mAssets;
    bool LoadFile(const std::string& path);
    std::string mSceneID;
    std::string mDefaultPath;
    std::optional<EnvironmentDesc> mInitial;
    std::string mPresetID = "Default";
    Snapshot mCurrent;
};

} // namespace toy::kit
