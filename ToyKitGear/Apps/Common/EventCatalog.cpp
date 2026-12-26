#include "KitCharacter/StateGraphJson.h"
#include "KitCore/FlowJson.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitPhase/PhaseJson.h"
#include "../../../Game/ProjectData.h"
#include "EventCatalog.h"
#include "Project.h"
#include "KitCore/FlowDefinition.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitCharacter/CharacterResolver.h"
#include <algorithm>
#include <fstream>
#include <regex>
#include <stdexcept>

std::shared_ptr<toy::kit::gear::EventCatalog> studio::Project::Events() const
{
    if (!events) events = std::make_shared<toy::kit::gear::EventCatalog>();
    return events;
}

const toy::kit::EventRegistry& studio::Project::CurrentEvents() const
{
    return Events()->Refresh(game);
}

namespace toy::kit::gear {
namespace fs = std::filesystem;

std::string CatalogReference::DisplayLocation() const
{
    if (line) return source + ":" + std::to_string(line);
    std::string label = source + " / " + location.ownerID;
    if (use == EventUse::Scenario)
    {
        label += " #" + std::to_string(location.routeIndex+1);
        if (scope) label += std::string(" [") + ToString(*scope) + "]";
        return label;
    }
    return label + " → " + location.targetID;
}

void EventCatalog::Open(const fs::path& game)
{
    EventCatalog next;
    next.root = game;
    if (game.empty()) { *this = std::move(next); return; }
    const auto path = game_entry::ProjectData(game).Resolve(toy::kit::DefinitionPaths::Events());
    next.existed = fs::exists(path);
    next.file.Open(path);
    next.saved = next.file.data.Build();
    *this = std::move(next);
}

const EventRegistry& EventCatalog::Refresh(const fs::path& game)
{
    if (root != game || (!game.empty() && file.ChangedOnDisk()))
    {
        if (Dirty()) throw std::runtime_error("Events.json changed while editing");
        Open(game);
    }
    return saved;
}

namespace {
// ソースは補助情報。静的に読めるリテラルと同じファイルの文字列定数だけを扱う。
void ScanSource(const fs::path& path, const std::string& location, std::vector<CatalogReference>& refs)
{
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open source");
    const bool lua = path.extension() == ".lua";
    static const std::regex literal(R"re((?:constexpr\s+auto|local)\s+(\w+)\s*=\s*["']([A-Za-z0-9_.]+)["'])re");
    static const std::regex call(R"re(\b(EmitSignal|emitSignal|ConnectSlot)\s*\(\s*(?:(?:(?:toy::kit::)?EventEmissionDesc\s*)?\{\s*\.event\s*=\s*)?(?:["']([^"']+)["']|(?:toy::kit::)?Events::(\w+)::(\w+)|(\w+))\s*[,}\)])re");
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
                if (end == line.npos) { line.clear(); break; }
                line.erase(0,end+2);
                block = false;
            }
            const auto start = line.find(lua ? "--[[" : "/*");
            const auto comment = line.find(lua ? "--" : "//");
            if (comment != line.npos && comment < start) { line.resize(comment); break; }
            if (start == line.npos) break;
            const auto end = line.find(lua ? "]]" : "*/", start+2);
            if (end == line.npos) { block = true; line.resize(start); break; }
            line.erase(start,end+2-start);
        }
        std::smatch match;
        if (std::regex_search(line,match,literal)) constants[match[1]] = match[2];
        if (line.find("Signal") == line.npos && line.find("ConnectSlot") == line.npos) continue;
        for (std::sregex_iterator it(line.begin(),line.end(),call), end; it != end; ++it)
        {
            const auto& m = *it;
            std::string name = m[2];
            if (m[3].matched) name = m[3].str() + "." + m[4].str();
            if (m[5].matched)
            {
                auto value = constants.find(m[5]);
                if (value == constants.end()) continue;
                name = value->second;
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
    transitions.clear();
    FlowProject project;
    errors.clear();
    const game_entry::ProjectData paths(root);
    auto inspect = [&](const fs::path& file, auto read) {
        auto location = studio::Utf8(file.lexically_relative(root));
        try { read(location); }
        catch (const std::exception& e) { errors.push_back(location + ": " + e.what()); }
    };
    auto collect = [&](const std::string& file, const auto& data, const fs::path& source = {}) {
        for (auto& ref : CollectEventReferences(data))
            references.push_back({std::move(ref),source,file});
    };
    const auto flow = paths.Resolve(DefinitionPaths::Flow());
    if (fs::exists(flow)) inspect(flow, [&](const auto& file) { project.flow = ReadFlow(flow); collect(file, project.flow, flow); });
    auto scripts = SceneDefinitionResolver::ReadScenarios(paths.Directory(toy::kit::DefinitionPaths::Scenarios));
    for (const auto& entry : scripts.files)
        inspect(entry.file, [&](const auto& file) {
            if (!entry.error.empty()) throw std::runtime_error(entry.error);
            collect(file,scripts.definitions.at(entry.id),entry.file);
        });
    project.scenarios = std::move(scripts.definitions);
    for (const auto& id : ListFlowScenes(paths))
    {
        const auto path = paths.Resolve(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Phases));
        if (!fs::exists(path)) continue;
        inspect(path, [&](const auto& file) {
            auto& scene = project.scenes[id];
            scene.phases = ReadPhases(path);
            collect(file,*scene.phases,path);
        });
    }
    transitions = project.ScenarioTransitions();
    inspect(paths.Resolve(DefinitionPaths::CharacterAPI()), [&](const auto&) {
        auto catalog = runtime::CharacterResolver::ForProject(paths, {}).registry;
        for (const auto& [id,data] : catalog.nativeGraphs) collect("C++ / "+id, data);
    });
    for (const auto& entry : fs::recursive_directory_iterator(root))
    {
        const auto& path = entry.path();
        if (entry.is_symlink() || !entry.is_regular_file()) continue;
        const auto ext = path.extension();
        if (ext == ".json" && path.parent_path() == paths.Directory(DefinitionPaths::StateGraphs))
            inspect(path, [&](const auto& file) { collect(file, runtime::ReadDefinition(path), path); });
        else if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".lua")
            inspect(path, [&](const auto& file) { ScanSource(path,file,references); });
    }
    std::ranges::sort(references, [](const auto& a, const auto& b) {
        return std::tie(a.name,a.source,a.line,a.location.ownerID,a.location.routeIndex) <
               std::tie(b.name,b.source,b.line,b.location.ownerID,b.location.routeIndex);
    });
}

void EventCatalog::Save()
{
    auto candidate = file.data.Build();
    Scan();
    // 走査できないファイルがある間も、未定義イベントを補う追加は許可する。
    if (!errors.empty())
        for (const auto& [name, desc] : saved.Definitions())
            if (!candidate.Find(name) || candidate.Get(name) != desc)
                throw std::invalid_argument("Incomplete event reference scan: " + errors.front());
    for (const auto& ref : references)
    {
        const auto issue = ref.Issue(candidate);
        if (!issue.empty() && ref.Issue(saved).empty())
            throw std::invalid_argument(ref.DisplayLocation() + ": " + issue);
    }
    file.Save(game_entry::ProjectData(root));
    saved = std::move(candidate);
    existed = true;
}
}
