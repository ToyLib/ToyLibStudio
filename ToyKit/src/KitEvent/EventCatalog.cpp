#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitCore/Flow/FlowJson.h"
#include "KitScenario/ScenarioJson.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitEvent/EventCatalog.h"
#include "KitCore/Flow/FlowDefinition.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitCharacter/Asset/CharacterResolver.h"
#include <algorithm>
#include <fstream>
#include <regex>
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

std::string CatalogReference::DisplayLocation() const
{
    if (line)
    {
        return source + ":" + std::to_string(line);
    }
    std::string label = source + " / " + location.ownerID;
    if (use == EventUse::SceneSlot)
    {
        return label + " / Scene Slot #" + std::to_string(location.routeIndex + 1) + " ← " + location.targetID;
    }
    if (use == EventUse::Scenario)
    {
        label += " #" + std::to_string(location.routeIndex+1);
        if (scope)
        {
            label += std::string(" [") + ToString(*scope) + "]";
        }
        return label;
    }
    return label + " → " + location.targetID;
}

void EventCatalog::Open()
{
    EventCatalog next(paths);
    next.opened = true;
    if (paths.GameRoot().empty())
    {
        *this = std::move(next);
        return;
    }
    const auto path = paths.Source(toy::kit::DefinitionPaths::Events());
    next.existed = fs::exists(path);
    next.file.Open(path);
    next.saved = next.file.data.Build();
    *this = std::move(next);
}

const EventRegistry& EventCatalog::Refresh()
{
    if (!opened || (!paths.GameRoot().empty() && file.ChangedOnDisk()))
    {
        if (Dirty())
        {
            throw std::runtime_error("Events.json changed while editing");
        }
        Open();
    }
    return saved;
}

namespace {
// ソースは補助情報。静的に読めるリテラルと同じファイルの文字列定数だけを扱う。
void ScanSource(const fs::path& path, const std::string& location, std::vector<CatalogReference>& refs,
                std::map<std::string, std::vector<std::string>>& progressReferences)
{
    std::ifstream in(path);
    if (!in)
    {
        throw std::runtime_error("Cannot open source");
    }
    const bool lua = path.extension() == ".lua";
    static const std::regex literal(R"re((?:constexpr\s+auto|local)\s+(\w+)\s*=\s*["']([A-Za-z0-9_.]+)["'])re");
    static const std::regex call(R"re(\b(EmitSignal|emitSignal|ConnectSlot|SetPhaseProgress)\s*\(\s*(?:(?:(?:toy::kit::)?EventEmissionDesc\s*)?\{\s*\.event\s*=\s*)?(?:["']([^"']+)["']|(?:toy::kit::)?Events::(\w+)::(\w+)|(\w+))\s*[,}\)])re");
    std::map<std::string,std::string> constants;
    std::string line;
    int number = 0;
    bool block = false;
    while (std::getline(in,line))
    {
        ++number;
        for (;;)
        {
            if (block)
            {
                const auto end = line.find(lua ? "]]" : "*/");
                if (end == line.npos)
                {
                    line.clear();
                    break;
                }
                line.erase(0,end+2);
                block = false;
            }
            const auto start = line.find(lua ? "--[[" : "/*");
            const auto comment = line.find(lua ? "--" : "//");
            if (comment != line.npos && comment < start)
            {
                line.resize(comment);
                break;
            }
            if (start == line.npos)
            {
                break;
            }
            const auto end = line.find(lua ? "]]" : "*/", start+2);
            if (end == line.npos)
            {
                block = true;
                line.resize(start);
                break;
            }
            line.erase(start,end+2-start);
        }
        std::smatch match;
        if (std::regex_search(line,match,literal))
        {
            constants[match[1]] = match[2];
        }
        if (line.find("Signal") == line.npos && line.find("ConnectSlot") == line.npos &&
            line.find("SetPhaseProgress") == line.npos)
        {
            continue;
        }
        for (std::sregex_iterator it(line.begin(),line.end(),call), end; it != end; ++it)
        {
            const auto& m = *it;
            std::string name = m[2];
            if (m[3].matched)
            {
                name = m[3].str() + "." + m[4].str();
            }
            if (m[5].matched)
            {
                auto value = constants.find(m[5]);
                if (value == constants.end())
                {
                    continue;
                }
                name = value->second;
            }
            if (m[1] == "SetPhaseProgress")
            {
                progressReferences[name].push_back(location + ":" + std::to_string(number));
                continue;
            }
            refs.push_back({{name,m[1] == "ConnectSlot" ? EventUse::Slot : EventUse::Signal,{}},
                            path,location,number});
        }
    }
}
}

void EventCatalog::Scan()
{
    references.clear();
    progressReferences.clear();
    transitions.clear();
    FlowProject project;
    errors.clear();
    const auto& root = paths.GameRoot();
    auto inspect = [&](const fs::path& file, auto read) {
        const auto text = file.lexically_relative(root).generic_u8string();
        const std::string location(reinterpret_cast<const char*>(text.data()), text.size());
        try { read(location); }
        catch (const std::exception& e) { errors.push_back(location + ": " + e.what()); }
    };
    auto collect = [&](const std::string& file, const auto& data, const fs::path& source = {}) {
        for (auto& ref : CollectEventReferences(data))
        {
            references.push_back({std::move(ref),source,file});
        }
    };
    const auto flow = paths.Source(DefinitionPaths::Flow());
    inspect(flow, [&](const auto& file) {
        if (auto definition = LoadFlow(flow))
        {
            project.flow = std::move(*definition);
            collect(file, project.flow, flow);
        }
    });
    auto scripts = ReadScenarios(paths);
    for (const auto& entry : scripts.files)
    {
        inspect(entry.file, [&](const auto& file) {
            if (!entry.error.empty())
            {
                throw std::runtime_error(entry.error);
            }
            collect(file,scripts.definitions.at(entry.id),entry.file);
        });
    }
    project.scenarios = std::move(scripts.definitions);
    for (const auto& id : SceneCatalog(paths).ids)
    {
        const auto path = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Phases));
        inspect(path, [&](const auto& file) {
            if (auto phases = LoadPhases(path))
            {
                collect(file, *phases, path);
                for (const auto& [phaseId, phase] : phases->phases)
                {
                    for (const auto& route : phase.transitions)
                    {
                        for (const auto& condition : route.conditions)
                        {
                            if (!condition.IsObjective())
                            {
                                progressReferences[condition.key].push_back(id + " / " + phaseId + " → " + route.next);
                            }
                        }
                    }
                }
                project.scenes[id].phases = std::move(phases);
            }
        });
    }
    for (const auto& name : paths.Files(DefinitionPaths::Objects, {".json"}))
    {
        const fs::path relative(std::u8string(name.begin(), name.end()));
        const auto path = paths.JsonSource(DefinitionPaths::Objects, relative);
        inspect(path, [&](const auto& file) { collect(file, ReadObject(path), path); });
    }
    std::map<std::string, CharacterDesc> actors;
    for (const auto& name : paths.Files(DefinitionPaths::Characters, {".json"}))
    {
        const fs::path relative(std::u8string(name.begin(), name.end()));
        const auto path = paths.JsonSource(DefinitionPaths::Characters, relative);
        inspect(path, [&](const auto& file) {
            const auto actor = character::ReadCharacter(path);
            collect(file, actor, path);
            actors.emplace(actor.id, actor);
        });
    }
    const auto sources = character::ReadSlotSources(paths);
    for (const auto& [id, actor] : actors)
    {
        try
        {
            character::ValidateSlotSources(actor, sources);
        }
        catch (const std::exception& e) { errors.push_back(id + ": " + e.what()); }
    }
    transitions = project.ScenarioTransitions();
    inspect(paths.Source(DefinitionPaths::CharacterAPI()), [&](const auto&) {
        auto catalog = runtime::CharacterResolver::ForProject(paths, {}).registry;
        for (const auto& [id,data] : catalog.nativeGraphs)
        {
            collect("C++ / "+id, data);
        }
    });
    for (const auto& logical : paths.Files(DefinitionPaths::StateGraphs, {".json"}))
    {
        const auto path = paths.Source(logical);
        if (path.parent_path() == paths.Directory(DefinitionPaths::StateGraphs))
        {
            inspect(path, [&](const auto& file) { collect(file, runtime::ReadDefinition(path), path); });
        }
    }
    for (const auto& entry : fs::recursive_directory_iterator(root))
    {
        const auto& path = entry.path();
        if (entry.is_symlink() || !entry.is_regular_file())
        {
            continue;
        }
        const auto ext = path.extension();
        if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".lua")
        {
            inspect(path, [&](const auto& file) { ScanSource(path, file, references, progressReferences); });
        }
    }
    std::ranges::sort(references, [](const auto& a, const auto& b) {
        return std::tie(a.name,a.source,a.line,a.location.ownerID,a.location.routeIndex) <
               std::tie(b.name,b.source,b.line,b.location.ownerID,b.location.routeIndex);
    });
}

void EventCatalog::Save()
{
    auto candidate = Preview();
    Scan();
    for (const auto& [key, label] : saved.ProgressKeys())
    {
        if (candidate.ProgressKeys().contains(key))
        {
            continue;
        }
        if (const auto it = progressReferences.find(key); it != progressReferences.end())
        {
            throw std::invalid_argument("Progress key in use: " + key + " / " + it->second.front());
        }
        if (!errors.empty())
        {
            throw std::invalid_argument("Incomplete progress reference scan: " + errors.front());
        }
    }
    // 走査できないファイルがある間も、未定義イベントを補う追加は許可する。
    if (!errors.empty())
    {
        for (const auto& [name, desc] : saved.Definitions())
        {
            if (!candidate.Find(name) || candidate.Get(name) != desc)
            {
                throw std::invalid_argument("Incomplete event reference scan: " + errors.front());
            }
        }
    }
    for (const auto& ref : references)
    {
        const auto issue = ref.Issue(candidate);
        if (!issue.empty() && ref.Issue(saved).empty())
        {
            throw std::invalid_argument(ref.DisplayLocation() + ": " + issue);
        }
    }
    file.Save(paths);
    saved = std::move(candidate);
    existed = true;
}
}
