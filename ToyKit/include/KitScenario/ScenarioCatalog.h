#pragma once

#include "KitScenario/ScenarioDesc.h"
#include "KitCore/DefinitionPaths.h"

namespace toy::kit {

struct ScenarioEntry
{
    std::filesystem::path file;
    std::string id, error;
};
std::vector<ScenarioEntry> ScanScenarios(const std::filesystem::path& directory);
// 定義データ/Scenarios 以下を再帰的に読み込み、ファイル名と独立した ID で参照する。
class ScenarioCatalog
{
public:
    static ScenarioCatalog Scan(const std::filesystem::path& directory);
    const auto& Files() const { return mFiles; }
    std::map<std::string,ScenarioDesc> TakeDefinitions() && { return std::move(mEntries); }
    void Load(const DefinitionPaths& paths);
    bool Contains(const std::string& id) const { return mEntries.contains(id); }
    const ScenarioDesc& Get(const std::string& eventID) const;

private:
    std::vector<ScenarioEntry> mFiles;
    std::map<std::string, ScenarioDesc> mEntries;
};

} // namespace toy::kit
