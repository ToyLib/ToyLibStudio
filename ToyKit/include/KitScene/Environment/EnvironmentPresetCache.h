#pragma once
#include "KitScene/Environment/EnvironmentAsset.h"
#include <map>
#include <memory>

namespace toy::kit {

// 実行中の切り替えは解決済みの設定と粒子だけを参照する。
class EnvironmentPresetCache
{
public:
    EnvironmentPresetCache(const EnvironmentDesc& initial, std::shared_ptr<const ParticleCatalog> catalog);
    const std::string& PresetID() const { return mCurrent; }
    const EnvironmentAsset& Current() const { return mPresets.at(mCurrent); }
    void Store(const std::string& id, const EnvironmentDesc& settings);
    bool Select(const std::string& id);
    void ReplaceParticleCatalog(std::shared_ptr<const ParticleCatalog> catalog);
    ParticleCatalog ParticlesFor(const EnvironmentDesc& settings) const;

private:
    std::shared_ptr<const ParticleCatalog> mCatalog;
    std::map<std::string, EnvironmentAsset> mPresets;
    std::string mCurrent{"Default"};
};

} // namespace toy::kit
