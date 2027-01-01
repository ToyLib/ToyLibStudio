#pragma once

#include "KitScene/Environment/EnvironmentDocument.h"
#include "KitScene/Environment/SceneEnvironment.h"
#include "KitScene/Audio/SceneAudioDocument.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include <optional>

namespace toy::kit {

class IScene;

// 各プリセットの保存先と競合検出用の原本を実行時キャッシュから分離する。
class EnvironmentDocuments
{
public:
    EnvironmentDocuments(EnvironmentPresetCache& cache, EnvironmentDocument initial);
    const EnvironmentDocument& Current() const { return mDocuments.at(mCache.PresetID()); }
    void Store(EnvironmentDocument document);
    bool Open(const std::string& path);
    bool OpenPreset(const std::string& id);
    bool Reload();
    bool Save(const EnvironmentDesc& settings);
    bool SaveAs(const std::string& path, const EnvironmentDesc& settings, bool useAsCurrent);
    bool Create(const std::string& id, const EnvironmentDesc& settings);

private:
    void Commit(EnvironmentDocument document);
    EnvironmentPresetCache& mCache;
    std::map<std::string, EnvironmentDocument> mDocuments;
};

class EnvironmentEditing
{
public:
    EnvironmentEditing(SceneEnvironment& environment, EnvironmentDocument initial);
    const EnvironmentDocument& Document() const { return mDocuments.Current(); }
    EnvironmentRuntime& Runtime() const { return mEnvironment.Runtime(); }
    bool HasUnsavedChanges() const { return Runtime().Settings() != Document().Settings(); }
    void Reset() { mEnvironment.Reset(); }
    void ApplyParticleSettings() { mEnvironment.ApplyParticleSettings(); }
    bool Open(const std::string& path);
    bool OpenPresetForEditing(const std::string& id);
    bool ReloadCurrentPreset();
    bool Save() { return mDocuments.Save(Runtime().Settings()); }
    bool SaveAs(const std::string& path, bool useAsCurrent = true)
    { return mDocuments.SaveAs(path, Runtime().Settings(), useAsCurrent); }
    bool CreatePreset(const std::string& id) { return mDocuments.Create(id, Runtime().Settings()); }

private:
    friend class SceneEditingSession;
    SceneEnvironment& mEnvironment;
    EnvironmentDocuments mDocuments;
};

// シーンの初期化時に取得した原本を編集に再利用し、終了時にまとめて破棄する。
class SceneEditingSession
{
public:
    explicit SceneEditingSession(IScene& scene) : mScene(scene) {}
    SceneEditingSession(const SceneEditingSession&) = delete;
    SceneEditingSession& operator=(const SceneEditingSession&) = delete;
    const SceneLayoutDocument* Layout() const { return mLayout ? &*mLayout : nullptr; }
    const SceneAudioDocument& Audio() const { return mAudio; }
    bool SaveAudioAs(const std::string& logicalPath, const SceneAudioDesc& settings);
    bool SaveAudio(const SceneAudioDesc& settings);
    EnvironmentEditing& Environment();

private:
    friend class IScene;
    void Clear();
    bool ReloadAudioDocument();
    void BindAudio(SceneAudioDocument document);
    void BindEnvironment(SceneEnvironment& environment, EnvironmentDocument initial);
    void InstallPresets(std::vector<EnvironmentDocument> presets);
    IScene& mScene;
    std::optional<SceneLayoutDocument> mLayout;
    SceneAudioDocument mAudio;
    std::optional<EnvironmentEditing> mEnvironment;
};

} // namespace toy::kit
