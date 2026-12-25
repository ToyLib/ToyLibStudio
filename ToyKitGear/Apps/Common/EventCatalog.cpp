#include "EventCatalog.h"
#include "Project.h"
#include "KitCore/FlowDefinition.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitCharacter/CharacterRegistry.h"
#include <algorithm>
#include <fstream>
#include <regex>
#include <stdexcept>

namespace toy::kit::gear {
namespace fs = std::filesystem;

std::string EventReference::Issue(const EventRegistry& registry) const
{
    try
    {
        const auto& desc = registry.Get(name);
        if (use == EventUse::Scenario) registry.Validate(registry.Make(name, fields));
        if (use == EventUse::Transition) desc.ValidateConditions(fields);
        return {};
    }
    catch (const std::exception& e) { return e.what(); }
}

void EventCatalog::Open(const fs::path& game)
{
    EventCatalog next;
    next.root = game;
    const auto path = game / "KitGear/Events.json";
    next.existed = fs::exists(path);
    next.file.Open(path);
    next.file.data.RegisterInto(next.saved);
    *this = std::move(next);
}

namespace {
// ソースは補助情報。静的に読めるリテラルと同じファイルの文字列定数だけを扱う。
void ScanSource(const fs::path& path, const std::string& location, std::vector<EventReference>& refs)
{
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open source");
    const bool lua = path.extension() == ".lua";
    static const std::regex literal(R"re((?:constexpr\s+auto|local)\s+(\w+)\s*=\s*["']([A-Za-z0-9_.]+)["'])re");
    static const std::regex call(R"re(\b(EmitSignal|emitSignal|ConnectSlot)\s*\(\s*(?:["']([^"']+)["']|(?:toy::kit::)?Events::(\w+)::(\w+)|(\w+))\s*[,\)])re");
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
            refs.push_back({name,location+":"+std::to_string(number),
                            m[1] == "ConnectSlot" ? EventUse::Slot : EventUse::Signal,{}});
        }
    }
}
}

void EventCatalog::Scan()
{
    references.clear();
    errors.clear();
    const auto gear = root / "KitGear";
    const GearPaths paths(root);
    auto inspect = [&](const fs::path& file, auto read) {
        auto location = studio::Utf8(file.lexically_relative(root));
        try { read(location); }
        catch (const std::exception& e) { errors.push_back(location + ": " + e.what()); }
    };
    auto transitions = [&](const std::string& where, const EventFilter& when) {
        references.push_back({when.event, where, EventUse::Transition, when.filter});
    };
    const auto flow = gear / "GameFlow.json";
    if (fs::exists(flow)) inspect(flow, [&](const auto& file) {
        const auto data = FlowDefinition::Load(flow);
        for (const auto& [id,node] : data.scenes)
            for (const auto& route : node.routes)
                transitions(file+" / "+id+" → "+route.target, route.when);
    });
    for (const auto& entry : ScanScenarios(paths.Directory(GearPaths::Scenarios)))
        inspect(entry.file, [&](const auto& file) {
            if (!entry.error.empty()) throw std::runtime_error(entry.error);
            const auto data = LoadScenario(entry.file);
            for (const auto& [id,line] : data.lines)
                for (size_t i = 0; i < line.routes.size(); ++i)
                {
                    const auto& route = line.routes[i];
                    if (!route.event.empty())
                        references.push_back({route.event,file+" / "+id+" #"+std::to_string(i+1),
                                              EventUse::Scenario, route.payload});
                }
        });
    for (const auto& key : paths.Files(GearPaths::Scenes,{".json"}))
    {
        const auto path = paths.Resolve(key);
        if (path.filename() != "Phases.json") continue;
        inspect(path, [&](const auto& file) {
            const auto data = ReadPhases(path);
            for (const auto& [id,phase] : data.phases)
                for (const auto& route : phase.transitions)
                    transitions(file+" / "+id+" → "+route.next, route.when);
        });
    }
    auto graph = [&](const std::string& file, const runtime::StateGraph& data) {
        for (const auto& r : data.transitions)
            if (r.condition.starts_with(runtime::EventPrefix))
                references.push_back({r.condition.substr(runtime::EventPrefix.size()),
                                      file+" / "+r.from+" → "+r.to, EventUse::Slot,{}});
    };
    inspect(gear / "Generated/CharacterAPI.json", [&](const auto&) {
        auto catalog = runtime::CharacterRegistry::ForProject(root, {});
        for (const auto& [id,data] : catalog.nativeGraphs) graph("C++ / "+id, data);
    });
    for (const auto& entry : fs::recursive_directory_iterator(root))
    {
        const auto& path = entry.path();
        if (entry.is_symlink() || !entry.is_regular_file()) continue;
        const auto ext = path.extension();
        if (ext == ".json" && path.parent_path() == gear / "StateGraphs")
            inspect(path, [&](const auto& file) { graph(file, runtime::ReadDefinition(path)); });
        else if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".lua")
            inspect(path, [&](const auto& file) { ScanSource(path,file,references); });
    }
    std::ranges::sort(references, [](const auto& a, const auto& b) {
        return std::tie(a.name,a.location) < std::tie(b.name,b.location);
    });
}

void EventCatalog::Save()
{
    EventRegistry candidate;
    file.data.RegisterInto(candidate);
    Scan();
    for (const auto& ref : references)
    {
        const auto issue = ref.Issue(candidate);
        if (!issue.empty() && ref.Issue(saved).empty())
            throw std::invalid_argument(ref.location + ": " + issue);
    }
    file.Save();
    saved = std::move(candidate);
    existed = true;
}
}
