#include "KitScene/EnvironmentPresetCache.h"
#include "Utils/Log.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace toy::kit {

EnvironmentPresetCache::EnvironmentPresetCache(EnvironmentDocument document,
                                             std::shared_ptr<const ParticleCatalog> catalog)
    : mDocument(std::move(document)), mCatalog(std::move(catalog))
{
    if (!mCatalog) throw std::invalid_argument("Missing particle catalog");
    if (mDocument.PresetID() != "Default") throw std::invalid_argument("Expected default environment");
    Store(mDocument);
}

void EnvironmentPresetCache::Store(const EnvironmentDocument& document)
{
    mPresets.insert_or_assign(document.PresetID(), Preset{
        document.mCurrent, ResolveEnvironmentParticles(*mCatalog, document.Settings())});
}

EnvironmentAsset EnvironmentPresetCache::Current() const
{
    return {mDocument.Settings(), mPresets.at(mDocument.PresetID()).particles};
}

void EnvironmentPresetCache::Prepare(const std::vector<std::string>& ids)
{
    auto document = mDocument;
    for (const auto& id : ids)
    {
        if (id == "Default") continue;
        if (!DefinitionPaths::ValidId(id) || !document.LoadNamedPreset(id))
        {
            LogError("Cannot load environment preset %s", id.c_str());
            continue;
        }
        Store(document);
    }
}

bool EnvironmentPresetCache::Select(const std::string& id)
{
    if (!mDocument.SupportsPresets() || id.empty()) return false;
    const auto it = mPresets.find(id);
    if (it == mPresets.end()) return false;
    mDocument.mCurrent = it->second.document;
    mDocument.mPresetID = id;
    return true;
}

bool EnvironmentPresetCache::Open(const std::string& path)
{
    if (!mDocument.Open(path)) return false;
    Store(mDocument);
    return true;
}

bool EnvironmentPresetCache::OpenForEditing(const std::string& id)
{
    if (!mDocument.SupportsPresets() || id.empty()) return false;
    if (id == "Default")
    {
        // ファイルのないシーンでは初期化時の設定に戻す。
        const auto& path = mPresets.at("Default").document.path;
        return path.empty() ? Select(id) : Open(path);
    }
    const auto ids = mDocument.Presets();
    if (std::find(ids.begin(), ids.end(), id) == ids.end() || !mDocument.LoadNamedPreset(id))
        return false;
    Store(mDocument);
    return true;
}

bool EnvironmentPresetCache::Reload()
{
    if (!mDocument.Reload()) return false;
    Store(mDocument);
    return true;
}

bool EnvironmentPresetCache::Save(const EnvironmentDesc& settings)
{
    if (!mDocument.Save(settings)) return false;
    Store(mDocument);
    return true;
}

bool EnvironmentPresetCache::SaveAs(const std::string& path, const EnvironmentDesc& settings, bool useAsCurrent)
{
    if (!useAsCurrent)
    {
        // コピーでは編集元の保存先と競合検出用の原本を変更しない。
        auto copy = mDocument;
        if (!copy.SaveAs(path, settings)) return false;
        if (!copy.PresetID().empty() && copy.PresetID() != mDocument.PresetID()) Store(copy);
        return true;
    }
    if (!mDocument.SaveAs(path, settings)) return false;
    Store(mDocument);
    return true;
}

bool EnvironmentPresetCache::Create(const std::string& id, const EnvironmentDesc& settings)
{
    if (!mDocument.CreatePreset(id, settings)) return false;
    Store(mDocument);
    return true;
}

ParticleCatalog EnvironmentPresetCache::RefreshParticles(const EnvironmentDesc& draft)
{
    for (auto& [id, preset] : mPresets)
        preset.particles = ResolveEnvironmentParticles(*mCatalog, preset.document.settings);
    return ResolveEnvironmentParticles(*mCatalog, draft);
}

} // namespace toy::kit
