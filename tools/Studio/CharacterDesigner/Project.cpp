#include "Project.h"
#include "LuaAssist.h"
#include "KitScript/LuaEngine.h"
#include "Utils/StringUtil.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <cstdio>
#include <sstream>
#include <cmath>
#include <iterator>
#include <stdexcept>

namespace character_designer {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

} // namespace

// 一覧表示時に Lua を実行しない。冒頭の数値リテラルの表だけを読み取る。
std::map<std::string, float> ScriptDefaults(const std::string& source)
{
    std::istringstream input(source);
    input.imbue(std::locale::classic());
    auto skip = [&] {
        while (input >> std::ws && input.peek() == '-')
        {
            input.get();
            if (input.peek() != '-') { input.unget(); break; }
            std::string comment;
            std::getline(input, comment);
            if (comment.starts_with("-[")) return false;
        }
        return true;
    };
    auto take = [&](char c) {
        if (!skip() || input.peek() != c) return false;
        input.get();
        return true;
    };
    auto identifier = [&] {
        std::string word;
        if (!skip()) return word;
        while (input.peek() == '_' || std::isalpha(input.peek()) ||
               (!word.empty() && std::isdigit(input.peek())))
            word += static_cast<char>(input.get());
        return word;
    };
    std::map<std::string, float> defaults;
    if (identifier() != "parameters" || !take('=') || !take('{')) return {};
    while (!take('}'))
    {
        auto key = identifier();
        float value;
        if (key.empty() || !take('=') || !skip() || !(input >> value) ||
            !std::isfinite(value) || !defaults.emplace(key, value).second) return {};
        if (take('}')) break;
        if (!take(',') && !take(';')) return {};
    }
    return defaults;
}

std::string PlayerScriptTemplate()
{
    return R"lua(function onInput(self)
    if self:isHitStopping() or not self:isMovable() then return end
    if self:pressed("A") then self:jump() end
    if self:pressed("B") then self:releaseTarget() end
    if self:pressed("L1") then self:selectPrevTarget() end
    if self:pressed("R1") then self:selectNextTarget() end
    if not self:isAirborne() then
        self:playMotion(self:isMoving() and "run" or "idle")
    end
end
)lua";
}

std::string NPCScriptTemplate(ScriptTemplate type)
{
    if (type == ScriptTemplate::Empty)
        return R"lua(function onStart(self)
    self.state = "Idle"
    print("NPC started")
end

function onUpdate(self, dt)
    -- ここに行動を書く
end
)lua";
    if (type == ScriptTemplate::LookAt)
        return R"lua(parameters = { noticeDistance = 8 }

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance < parameters.noticeDistance then
        self.state = "Watching"
        self:lookAtTarget()
    else
        self.state = "Idle"
    end
    self:playAnimation(self.idleClip)
end
)lua";

    return R"lua(-- ターゲットを追いかけ、指定した距離で止まります。
parameters = { speed = 2, stopDistance = 2 }

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance > parameters.stopDistance and dt > 0 then
        self.state = "Following"
        self:lookAtTarget()
        self:playAnimation(self.walkClip)
        self:moveForward(math.min(parameters.speed, (distance - parameters.stopDistance) / dt))
    else
        self.state = "Idle"
        self:playAnimation(self.idleClip)
        self:stop()
    end
end
)lua";
}

std::vector<std::string> ListScripts(const fs::path& assets)
{
    std::vector<std::string> result;
    std::error_code ec;
    const auto root = assets / "Scripts";
    if (!fs::is_directory(fs::symlink_status(root, ec))) return result;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".lua" || !fs::is_regular_file(it->symlink_status(ec))) continue;
        auto relative = Utf8(it->path().lexically_relative(assets));
        if (toy::kit::character::ValidNPCScript(relative)) result.push_back(relative);
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::string ReadScript(const fs::path& assets, const std::string& script)
{
    const auto file = toy::kit::character::NPCScriptPath(assets, script);
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read " + script);
    std::string text{std::istreambuf_iterator<char>(input), {}};
    if (text.find('\0') != std::string::npos) throw std::runtime_error("Expected Lua text.");
    return text;
}

static void WriteText(const fs::path& file, const std::string& source, bool replace)
{
    fs::create_directories(file.parent_path());
    auto output = file;
    if (replace) output += ".tmp";
#ifdef _WIN32
    auto* stream = _wfopen(output.c_str(), L"wbx");
#else
    auto* stream = std::fopen(output.c_str(), "wbx");
#endif
    if (!stream) throw std::runtime_error("Cannot create file. Check the name and permissions.");
    const bool written = std::fwrite(source.data(), 1, source.size(), stream) == source.size();
    std::error_code ec;
    if (std::fclose(stream) == 0 && written)
    {
        if (!replace) return;
        fs::rename(output, file, ec);
        if (!ec) return;
    }
    fs::remove(output, ec);
    throw std::runtime_error("Cannot save " + file.string());
}

// 新規は排他作成。編集中に外部で変更されたファイルは上書きしない。
void SaveScript(const fs::path& assets, const std::string& script, const std::string& source,
                const std::string* original)
{
    auto file = toy::kit::character::NPCScriptPath(assets, script);
    if (file.empty()) throw std::runtime_error("Invalid script path.");
    if (original && ReadScript(assets, script) != *original)
        throw std::runtime_error("ファイルが変更されました。開き直してください。");
    WriteText(file, source, original != nullptr);
}

std::string LuaTemplate()
{
    return R"(---@type StateBehavior
local M = {}

---@param ctx BehaviorContext
function M:onEnter(ctx)
end

---@param ctx BehaviorContext
---@param input InputState
function M:onInput(ctx, input)
end

---@param ctx BehaviorContext
---@param dt number
function M:onTick(ctx, dt)
end

return M
)";
}

void BehaviorDraft::Apply(rt::CharacterRegistry& registry) const
{
    for (const auto& [id, spec] : scripts)
    {
        if (registry.behaviors.contains(id) && !originals.contains(id))
            throw std::runtime_error("Behavior ID already exists: " + id);
        registry.behaviors[id] = spec;
    }
}

std::string BehaviorDraft::Name(const Project& project, std::string base) const
{
    while (base.find("__") != std::string::npos) base.erase(base.find("__"), 1);
    if (!ValidId(base)) throw std::invalid_argument("Invalid Behavior ID: " + base);
    for (int n = 1; ; ++n)
    {
        const auto name = n == 1 ? base : base + std::to_string(n);
        const auto id = project.game.filename().string() + "." + name;
        if (!scripts.contains(id) && !fs::exists(project.game / "Studio/LuaBehaviors" / (id + ".json")) &&
            !fs::exists(project.game / "Assets/Scripts" / (name + ".lua"))) return name;
    }
}

std::string BehaviorDraft::Add(const Project& project, const std::string& name, Spec spec, std::string source)
{
    if (!ValidId(name) || Name(project, name) != name) throw std::invalid_argument("Invalid or duplicate Lua name: " + name);
    const auto id = project.game.filename().string() + "." + name;
    spec.preset = spec.catalogOnly = false;
    spec.create = {};
    spec.script = "Scripts/" + name + ".lua";
    spec.requiredActions = ScanActions(source).ids;
    spec.draftSource = std::move(source);
    scripts.emplace(id, std::move(spec));
    return id;
}

std::string BehaviorDraft::Copy(const Project& project, const std::string& name,
                                const rt::CharacterRegistry& registry, const std::string& id)
{
    auto spec = registry.behaviors.at(id);
    if (spec.script.empty()) throw std::invalid_argument("Missing Lua: " + id);
    std::string text;
    if (spec.draftSource) text = *spec.draftSource;
    else
    {
        std::ifstream input(registry.ScriptPath(spec), std::ios::binary);
        if (!input) throw std::runtime_error("Cannot read " + spec.script);
        text.assign(std::istreambuf_iterator<char>(input), {});
    }
    // Older behaviors may start with a local module import. Embed the module in
    // the copy so editing an existing helper does not change the new character.
    const std::string call = " = require(\"";
    const auto end = text.find('\n');
    const auto line = text.substr(0, end);
    const auto pos = line.find(call);
    if (line.starts_with("local ") && pos != std::string::npos && line.ends_with("\")"))
    {
        const auto start = pos + call.size();
        const auto module = line.substr(start, line.size() - start - 2);
        if (ValidId(module))
        {
            const auto body = ReadScript(project.game / "Assets", "Scripts/" + module + ".lua");
            text.replace(pos, line.size() - pos, " = (function()\n" + body + "\nend)()");
        }
    }
    return Add(project, name, std::move(spec), std::move(text));
}

void BehaviorDraft::Edit(const std::string& id, Spec spec, const std::string& original, const std::string& source)
{
    if (spec.preset || spec.script.empty()) throw std::invalid_argument("Read-only Behavior: " + id);
    if (!scripts.contains(id))
    {
        originals.emplace(id, original);
        originalActions.emplace(id, spec.requiredActions);
    }
    spec.requiredActions = ScanActions(source).ids;
    spec.draftSource = source;
    scripts[id] = std::move(spec);
}

namespace {
Json Declaration(const std::string& id, const BehaviorDraft::Spec& spec)
{
    Json data{{"version", 1}, {"id", id}, {"script", spec.script},
              {"requiredActions", spec.requiredActions}, {"defaults", spec.defaults}};
    if (!spec.description.empty()) data["description"] = spec.description;
    if (!spec.parameterSchema.empty()) data["parameterSchema"] = spec.parameterSchema;
    for (const auto& [key, f] : spec.fields)
        data["fields"][key] = {{"label", f.label}, {"unit", f.unit}, {"min", f.min},
                               {"max", f.max}, {"step", f.step}};
    return data;
}
} // namespace

void BehaviorDraft::Save(const Project& project, CharacterData& actor, rt::StateGraph graph,
                         const std::string& baseline, const std::string& newGraph,
                         const fs::path& characterDirectory, bool overwriteCharacter) const
{
    const auto assets = project.game / "Assets";
    const auto studio = project.game / "Studio";
    BehaviorIndex index;
    index.Refresh(project);
    const bool fresh = baseline.empty();
    if (!fresh && (!index.definitions.contains(graph.id) ||
        rt::DefinitionJson(index.definitions.at(graph.id)) != baseline))
        throw std::runtime_error("State Graph changed externally: " + graph.id);

    auto data = actor;
    auto pending = *this;
    auto registry = rt::CharacterRegistry::ForProject(project.game, data);
    for (const auto& [id, text] : originals)
    {
        const auto& spec = registry.behaviors.at(id);
        if (spec.requiredActions != originalActions.at(id))
            throw std::runtime_error("Action declaration changed externally: " + id);
        if (spec.script != scripts.at(id).script || ReadScript(assets, spec.script) != text)
            throw std::runtime_error("Lua changed externally: " + id);
    }
    for (auto& [id, spec] : pending.scripts)
        spec.requiredActions = ScanActions(*spec.draftSource).ids;
    pending.Apply(registry);
    const auto& owners = index.users[graph.id];
    const bool foreign = std::ranges::any_of(owners, [&](const auto& id) { return id != data.id; });
    const bool fork = fresh || foreign || !newGraph.empty() || !characterDirectory.empty();
    if (fork)
    {
        const auto base = newGraph.empty() ? data.id : newGraph;
        if (!ValidId(base)) throw std::invalid_argument("Invalid graph name");
        graph.id = base;
        if (newGraph.empty())
            for (int n = 2; index.definitions.contains(graph.id); ++n) graph.id = base + std::to_string(n);
        if (index.definitions.contains(graph.id)) throw std::runtime_error("Graph already exists: " + graph.id);
    }
    data.stateGraph = graph.id;
    std::set<std::string> otherFiles;
    for (const auto& [id, other] : index.definitions)
        if (id != graph.id)
            for (const auto& row : other.states)
                if (row.implementation == "Lua" && registry.behaviors.contains(row.behavior))
                    otherFiles.insert(registry.behaviors.at(row.behavior).script);

    std::set<std::string> used;
    for (auto& row : graph.states)
    {
        if (row.implementation != "Lua") continue;
        const auto& spec = registry.behaviors.at(row.behavior);
        if (spec.preset) continue;
        const bool staged = scripts.contains(row.behavior) && !originals.contains(row.behavior);
        // Legacy modules can also be required indirectly. Never overwrite them from the editor.
        const bool legacyEdit = originals.contains(row.behavior) && !spec.script.starts_with("Scripts/" + actor.id + "_");
        // Catalog-owned declarations have no writable requiredActions. Fork those on edit.
        bool catalog = false;
        if (!legacyEdit && originals.contains(row.behavior))
        {
            std::ifstream in(studio / "LuaBehaviors" / (row.behavior + ".json"));
            catalog = !Json::parse(in).contains("requiredActions");
        }
        if (!staged && (fork || otherFiles.contains(spec.script) || legacyEdit || catalog))
        {
            const auto name = pending.Name(project, data.id + "_" + row.id);
            row.behavior = pending.Copy(project, name, registry, row.behavior);
        }
        used.insert(row.behavior);
    }
    for (const auto& [id, spec] : pending.scripts)
        if (!scripts.contains(id) && !registry.behaviors.emplace(id, spec).second)
            throw std::runtime_error("Behavior ID already exists: " + id);
    registry.Validate(data, graph);
    for (const auto& id : used)
        if (const auto it = pending.scripts.find(id); it != pending.scripts.end())
        {
            const auto& source = *it->second.draftSource;
            if (auto error = toy::kit::LuaEngine::CheckSyntax(source); !error.empty())
                throw std::runtime_error(id + ": " + error);
            const auto usage = ScanActions(source);
            if (!usage.dynamicLines.empty() && !usage.annotated)
                throw std::runtime_error(id + " L" + std::to_string(usage.dynamicLines.front()) +
                                         ": 動的な Action の候補を -- @action ID で指定してください。");
        }

    // Publish dependencies first. The graph or the character reference is the last write.
    std::vector<fs::path> created;
    std::vector<std::string> replaced;
    std::map<fs::path, std::string> declarations;
    try
    {
        for (const auto& id : used)
        {
            if (!pending.scripts.contains(id)) continue;
            const auto& spec = pending.scripts.at(id);
            if (originals.contains(id))
            {
                SaveScript(assets, spec.script, *spec.draftSource, &originals.at(id));
                replaced.push_back(id);
                if (spec.requiredActions != originalActions.at(id))
                {
                    const auto file = studio / "LuaBehaviors" / (id + ".json");
                    std::ifstream in(file, std::ios::binary);
                    std::string bytes{std::istreambuf_iterator<char>(in), {}};
                    auto json = Json::parse(bytes);
                    if (json.at("requiredActions") != originalActions.at(id) || json.at("script") != spec.script)
                        throw std::runtime_error("Declaration changed externally: " + id);
                    json["requiredActions"] = spec.requiredActions;
                    WriteText(file, json.dump(2) + "\n", true);
                    declarations.emplace(file, std::move(bytes));
                }
                continue;
            }
            SaveScript(assets, spec.script, *spec.draftSource, nullptr);
            created.push_back(assets / spec.script);
            const auto path = studio / "LuaBehaviors" / (id + ".json");
            if (!JsonHelper::CreateNewFile(path, Declaration(id, spec)))
                throw std::runtime_error("Cannot create " + path.string());
            created.push_back(path);
        }
        index.Validate(project, data, graph);
        if (!characterDirectory.empty() && !fork)
            throw std::logic_error("Saving a character and graph requires a new graph");
        rt::WriteDefinition(studio / "StateGraphs", graph, !fork);
        if (fork) created.push_back(studio / "StateGraphs" / (graph.id + ".json"));
        if (!characterDirectory.empty())
            toy::kit::character::SaveCharacter(characterDirectory, data, overwriteCharacter, assets);
    }
    catch (...)
    {
        std::string failed;
        for (auto it = created.rbegin(); it != created.rend(); ++it)
        {
            std::error_code ec;
            fs::remove(*it, ec);
            if (ec) failed += " " + it->string();
        }
        for (const auto& [file, bytes] : declarations)
        {
            try { WriteText(file, bytes, true); }
            catch (...) { failed += " " + file.string(); }
        }
        for (const auto& id : replaced)
        {
            const auto& spec = pending.scripts.at(id);
            try { SaveScript(assets, spec.script, originals.at(id), &*spec.draftSource); }
            catch (...) { failed += " " + spec.script; }
        }
        if (!failed.empty()) throw std::runtime_error("Cannot restore:" + failed);
        throw;
    }
    actor.stateGraph = graph.id;
}

void CreateLuaBehavior(const Project& project, const std::string& name, const std::vector<std::string>& actions,
                       const toy::kit::character::BehaviorArgs& defaults)
{
    if (!ValidId(name)) throw std::invalid_argument("Invalid Behavior ID");
    auto id = project.game.filename().string() + "." + name;
    auto script = "Scripts/" + name + ".lua";
    auto dir = project.game / "Studio/LuaBehaviors";
    fs::create_directories(dir);
    const auto declaration = dir / (id + ".json");
    Json spec{{"id", id}, {"version", 1}, {"requiredActions", actions}, {"script", script}};
    if (!defaults.empty()) spec["defaults"] = defaults;
    SaveScript(project.game / "Assets", script, LuaTemplate(), nullptr);
    if (!JsonHelper::CreateNewFile(declaration, spec))
    {
        fs::remove(project.game / "Assets" / script);
        throw std::runtime_error("Cannot create " + declaration.string());
    }
}

std::vector<CharacterEntry> ListCharacters(const fs::path& directory)
{
    std::vector<CharacterEntry> entries;
    for (const auto& item : fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied))
    {
        const auto& file = item.path();
        if (file.extension() != ".json" || !item.is_regular_file()) continue;
        auto label = Utf8(file.lexically_relative(directory).replace_extension());
        std::ifstream input(file);
        const auto data = Json::parse(input, nullptr, false);
        if (data.is_object() && data.contains("name") && data["name"].is_string())
        {
            const auto name = data["name"].get<std::string>();
            if (!name.empty() && name != label) label += "    " + name;
        }
        entries.push_back({file, label});
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    return entries;
}

// 選択した実ファイルを、キャラクター定義に保存する Studio/Models または ToyKit/Models の論理パスに戻す。
// ファイルダイアログから直接選んだ場合も、解決後の拡張子と配置先をここで検査する。
std::string ModelPath(const fs::path& game, const fs::path& file)
{
    const toy::kit::StudioPaths paths(game);
    using toy::kit::StudioPaths;
    const auto model = fs::canonical(file);
    const auto ext = StringUtil::ToLower(Utf8(model.extension()));
    if (ext != ".gltf" && ext != ".glb")
        throw std::runtime_error("glTF または GLB 形式のモデルを指定してください。");
    if (fs::is_regular_file(model))
    {
        for (const auto* mount : {StudioPaths::Root, StudioPaths::Standard})
        {
            const auto prefix = fs::path(mount) / StudioPaths::Models;
            const auto root = paths.Resolve(prefix);
            if (!fs::is_directory(root)) continue;
            const auto relative = model.lexically_relative(fs::canonical(root));
            if (!relative.empty() && *relative.begin() != "..") return Utf8(prefix / relative);
        }
    }
    throw std::runtime_error("ゲームまたは ToyKit の Models 内にあるモデルを指定してください。");
}

int FindClip(const std::vector<std::string>& clips, const std::string& name)
{
    auto lower = [](std::string text)
    {
        for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    };
    const auto wanted = lower(name);
    for (std::size_t i = 0; i < clips.size(); ++i)
        if (lower(clips[i]) == wanted) return static_cast<int>(i);
    for (std::size_t i = 0; i < clips.size(); ++i)
        if (lower(clips[i].substr(clips[i].rfind('|') + 1)) == wanted) return static_cast<int>(i);
    return -1;
}
void BehaviorIndex::Validate(const Project& project, const CharacterData& c, const rt::StateGraph& d) const
{
    try
    {
        const auto registry = rt::CharacterRegistry::ForProject(project.game, c);
        registry.Validate(c, d);
        for (const auto& state : d.states)
        {
            const auto& spec = registry.behaviors.at(state.behavior);
            const auto& script = spec.script;
            if (!script.empty() && !fs::is_regular_file(registry.ScriptPath(spec)))
                throw std::runtime_error(state.id + ": missing " + script);
        }
    }
    catch (const std::exception& e) { throw std::runtime_error(c.id + " / " + d.id + ": " + e.what()); }
}

void BehaviorIndex::Refresh(const Project& project)
{
    *this = {};
    const auto dir = project.game / "Studio/StateGraphs";
    if (!fs::is_directory(dir)) return;
    std::set<std::string> found;
    for (const auto& file : fs::recursive_directory_iterator(dir))
    {
        if (file.path().extension() != ".json") continue;
        const auto id = Utf8(file.path().stem());
        if (!found.insert(id).second) issues.push_back("Duplicate behavior ID: " + id);
        if (file.path().parent_path() != dir)
        {
            issues.push_back("Expected StateGraphs/" + id + ".json: " + Utf8(file.path()));
            continue;
        }
        try { definitions.emplace(id, rt::ReadDefinition(file.path())); }
        catch (const std::exception& e) { issues.push_back(id + ": " + e.what()); }
    }
    for (const auto& entry : ListCharacters(project.Characters()))
    {
        try
        {
            auto c = toy::kit::character::ReadCharacter(entry.file);
            if (c.stateGraph.empty()) continue;
            if (entry.file.stem() != c.id || !characters.emplace(c.id, c).second)
                throw std::runtime_error("Duplicate or mismatched character ID: " + c.id);
            users[c.stateGraph].push_back(c.id);
            if (!definitions.contains(c.stateGraph)) throw std::runtime_error(c.id + ": missing " + c.stateGraph);
            Validate(project, c, definitions.at(c.stateGraph));
        }
        catch (const std::exception& e) { issues.push_back(Utf8(entry.file.filename()) + ": " + e.what()); }
    }
}

void BehaviorIndex::Save(const Project& project, const rt::StateGraph& d, bool overwrite)
{
    Refresh(project);
    if (overwrite != definitions.contains(d.id)) throw std::runtime_error("Definition changed or duplicate ID: " + d.id);
    for (const auto& id : users[d.id]) Validate(project, characters.at(id), d);
    rt::WriteDefinition(project.game / "Studio/StateGraphs", d, overwrite);
    Refresh(project);
}

} // namespace character_designer
