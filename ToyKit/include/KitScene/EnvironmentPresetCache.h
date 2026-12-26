#pragma once

#include "KitScene/EnvironmentAsset.h"
#include "KitScene/EnvironmentDocument.h"
#include <memory>

namespace toy::kit {

// シーン単位の保存済み設定と解決済み粒子。編集中の値や Actor は保持しない。
class EnvironmentPresetCache
{
public:
    EnvironmentPresetCache(EnvironmentDocument document, std::shared_ptr<const ParticleCatalog> catalog);
    const EnvironmentDocument& Document() const { return mDocument; }
    EnvironmentAsset Current() const;
    bool Select(const std::string& id);
    bool Open(const std::string& path);
    bool OpenForEditing(const std::string& id);
    bool Reload();
    bool Save(const EnvironmentDesc& settings);
    bool SaveAs(const std::string& path, const EnvironmentDesc& settings, bool useAsCurrent);
    bool Create(const std::string& id, const EnvironmentDesc& settings);
    ParticleCatalog RefreshParticles(const EnvironmentDesc& draft);

private:
    friend class IScene;
    // シーン初期化時、EnvironmentDocument が列挙した名前だけを受け取る。
    void Prepare(const std::vector<std::string>& ids);
    struct Preset
    {
        EnvironmentDocument::Snapshot document;
        ParticleCatalog particles;
    };
    void Store(const EnvironmentDocument& document);
    EnvironmentDocument mDocument;
    std::shared_ptr<const ParticleCatalog> mCatalog;
    std::map<std::string, Preset> mPresets;
};

} // namespace toy::kit
