#include "KitScenario/ScenarioCatalog.h"
#include "KitScenario/ScenarioJson.h"
#include "Utils/Log.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

namespace {
std::vector<ScenarioEntry> ReadDirectory(const std::filesystem::path& root,
                                         std::map<std::string, ScenarioDesc>* catalog)
{
    namespace fs = std::filesystem;
    std::vector<ScenarioEntry> entries;
    std::map<std::string, int> counts;
    if (!fs::exists(root))
    {
        return entries;
    }
    for (const auto& file : fs::recursive_directory_iterator(root))
    {
        if (!file.is_regular_file() || file.path().extension() != ".json")
        {
            continue;
        }
        ScenarioEntry entry{file.path(), {}, {}};
        try
        {
            auto scenario = LoadScenario(file.path());
            entry.id = scenario.eventID;
            if (catalog) catalog->emplace(entry.id, std::move(scenario));
            ++counts[entry.id];
        }
        catch (const std::exception& e)
        {
            entry.error = e.what();
        }
        entries.push_back(std::move(entry));
    }
    for (auto& entry : entries)
    {
        if (counts[entry.id] > 1)
        {
            entry.error = "Duplicate eventID";
            if (catalog) catalog->erase(entry.id);
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.id == b.id ? a.file < b.file : a.id < b.id;
    });
    return entries;
}

} // namespace

std::vector<ScenarioEntry> ScanScenarios(const std::filesystem::path& directory)
{
    return ReadDirectory(directory, nullptr);
}

ScenarioCatalog ScenarioCatalog::Scan(const std::filesystem::path& directory)
{
    ScenarioCatalog catalog;
    catalog.mFiles = ReadDirectory(directory,&catalog.mEntries);
    return catalog;
}

void ScenarioCatalog::Load(const DefinitionPaths& paths)
{
    *this = Scan(paths.Directory(DefinitionPaths::Scenarios));
    for (const auto& entry : mFiles)
        if (!entry.error.empty())
            toy::LogError("%s [%s]: %s", entry.file.string().c_str(), entry.id.c_str(), entry.error.c_str());
}

const ScenarioDesc& ScenarioCatalog::Get(const std::string& eventID) const
{
    auto it = mEntries.find(eventID);
    if (it == mEntries.end())
    {
        throw std::runtime_error("Unavailable scenario eventID: " + eventID);
    }
    return it->second;
}

} // namespace toy::kit
