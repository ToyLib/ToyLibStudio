#include "Project.h"
#include "LuaAssist.h"
#include "KitCore/ProjectPaths.h"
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

// 判定は Kit と共有し、編集画面では修正する行とクリップ番号を示す。
std::string MotionIssue(const CharacterDesc& data, std::size_t clipCount)
{
    using namespace toy::kit::character;
    if (ValidMotions(data, clipCount))
    {
        return {};
    }
    std::string issue = "Animation で範囲外のクリップを変更してください。";
    auto report = [&](const char* group, const char* label, int clip) {
        if (static_cast<std::size_t>(clip) >= clipCount)
        {
            issue += std::string(" ") + group + label + " (" + std::to_string(clip) + ")";
        }
    };
    for (const auto& binding : MotionBindings)
    {
        if (data.UsesMotion(binding))
        {
            report(data.role == CharacterRole::Player ? "Common / " : "", binding.label, data.motions.*binding.member);
        }
    }
    for (const auto& [key, index] : data.motions.custom)
    {
        report("PlayMotion / ", key.c_str(), index);
    }
    if (data.role == CharacterRole::Player && data.player)
    {
        for (const auto& binding : PlayerMotionBindings)
        {
            if (const auto clip = data.player->motions.*binding.setting)
            {
                report("Player / ", binding.label, *clip);
            }
        }
    }
    return issue;
}

static std::string ReadLuaText(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot read " + Utf8(file));
    }
    std::string text{std::istreambuf_iterator<char>(input), {}};
    if (text.find('\0') != std::string::npos)
    {
        throw std::runtime_error("Expected Lua text.");
    }
    return text;
}

std::string ReadScript(const fs::path& gameRoot, const std::string& script)
{
    return ReadLuaText(toy::kit::character::BehaviorScriptPath(gameRoot, script));
}

static void WriteText(const fs::path& file, const std::string& source, bool replace)
{
    fs::create_directories(file.parent_path());
    auto output = file;
    if (replace)
    {
        output += ".tmp";
    }
#ifdef _WIN32
    auto* stream = _wfopen(output.c_str(), L"wbx");
#else
    auto* stream = std::fopen(output.c_str(), "wbx");
#endif
    if (!stream)
    {
        throw std::runtime_error("Cannot create file. Check the name and permissions.");
    }
    const bool written = std::fwrite(source.data(), 1, source.size(), stream) == source.size();
    std::error_code ec;
    if (std::fclose(stream) == 0 && written)
    {
        if (!replace)
        {
            return;
        }
        fs::rename(output, file, ec);
        if (!ec)
        {
            return;
        }
    }
    fs::remove(output, ec);
    throw std::runtime_error("Cannot save " + file.string());
}

// 新規は排他作成。編集中に外部で変更されたファイルは上書きしない。
void SaveScript(const fs::path& gameRoot, const std::string& script, const std::string& source,
                const std::string* original)
{
    auto file = toy::kit::character::BehaviorScriptPath(gameRoot, script);
    if (file.empty())
    {
        throw std::runtime_error("Invalid script path.");
    }
    if (original && ReadScript(gameRoot, script) != *original)
    {
        throw std::runtime_error("ファイルが変更されました。開き直してください。");
    }
    WriteText(file, source, original != nullptr);
}

const std::vector<LuaTemplate>& LuaTemplates()
{
    static const std::vector<LuaTemplate> templates{
        {"Empty", "初期化・入力・更新の空の関数から始めます。", {}},
        {"Timed", "一定時間ごとに対象の方向を向きます。", {
            {"intervalSec", 2, {"判定間隔", "s", .05f, 60, .05f}}}},
        {"DistanceBased", "対象との距離に応じて前進・待機・後退を切り替えます。", {
            {"desiredDistance", 4, {"理想の距離", "m", 0, 100, .1f}},
            {"tolerance", 1, {"許容幅", "m", 0, 100, .1f}},
            {"forwardSpeed", 3, {"前進速度", "m/s", .1f, 50, .1f}},
            {"backSpeed", 2, {"後退速度", "m/s", .1f, 50, .1f}}}},
        {"RandomChoice", "一定時間ごとに歩行か待機を抽選します。", {
            {"choiceSec", 3, {"抽選間隔", "s", .05f, 60, .05f}},
            {"walkChance", .5f, {"歩く確率", "", 0, 1, .01f}},
            {"radius", 3, {"移動半径", "m", 0, 100, .1f}},
            {"walkSpeed", 2, {"歩行速度", "m/s", .1f, 50, .1f}}}},
        {"ActionSequence", "近接攻撃の完了を待ってから後退し、再び接近します。", {
            {"retreatSec", .8f, {"後退時間", "s", 0, 10, .05f}}}},
        {"Combat", "間合いに入ると近接攻撃し、次の攻撃まで対象を観察します。", {
            {"cooldownSec", 1, {"攻撃後の待ち時間", "s", 0, 60, .05f}}}}
    };
    return templates;
}

BehaviorDraft::Spec LoadLuaTemplate(const Project& project, std::size_t index)
{
    const auto& item = LuaTemplates().at(index);
    const auto dir = toy::kit::ProjectPaths::StandardRoot(project.game) / "Scripts/Templates";
    const auto file = dir / (item.name + ".lua");
    if (!fs::is_regular_file(fs::symlink_status(file)))
    {
        throw std::runtime_error("Cannot read " + Utf8(file));
    }
    BehaviorDraft::Spec spec;
    spec.description = item.description;
    spec.draftSource = ReadLuaText(file);
    if (const auto error = toy::kit::LuaEngine::CheckSyntax(*spec.draftSource); !error.empty())
    {
        throw std::runtime_error(item.name + ".lua " + error);
    }
    spec.requiredActions = ScanActions(*spec.draftSource).ids;
    for (const auto& param : item.parameters)
    {
        spec.defaults.emplace(param.key, param.value);
        spec.fields.emplace(param.key, param.field);
    }
    return spec;
}

void BehaviorDraft::Apply(rt::CharacterRegistry& registry) const
{
    for (const auto& [id, spec] : scripts)
    {
        if (registry.behaviors.contains(id) && !originals.contains(id))
        {
            throw std::runtime_error("Behavior ID already exists: " + id);
        }
        registry.behaviors[id] = spec;
    }
}

std::string BehaviorDraft::Name(const Project& project, std::string base) const
{
    while (base.find("__") != std::string::npos)
    {
        base.erase(base.find("__"), 1);
    }
    if (!ValidId(base))
    {
        throw std::invalid_argument("Invalid Behavior ID: " + base);
    }
    for (int n = 1; ; ++n)
    {
        const auto name = n == 1 ? base : base + std::to_string(n);
        const auto id = project.game.filename().string() + "." + name;
        if (!scripts.contains(id) && !fs::exists(project.game / toy::kit::character::BehaviorDirectory / (name + ".json")) &&
            !fs::exists(project.game / toy::kit::character::BehaviorDirectory / (name + ".lua")))
        {
            return name;
        }
    }
}

std::string BehaviorDraft::Add(const Project& project, const std::string& name, Spec spec, std::string source)
{
    if (!ValidId(name) || Name(project, name) != name)
    {
        throw std::invalid_argument("Invalid or duplicate Lua name: " + name);
    }
    const auto id = project.game.filename().string() + "." + name;
    spec.preset = spec.catalogOnly = false;
    spec.library = {};
    spec.create = {};
    spec.script = name + ".lua";
    spec.requiredActions = ScanActions(source).ids;
    spec.draftSource = std::move(source);
    scripts.emplace(id, std::move(spec));
    return id;
}

std::string BehaviorDraft::Copy(const Project& project, const std::string& name,
                                const rt::CharacterRegistry& registry, const std::string& id)
{
    auto spec = registry.behaviors.at(id);
    if (spec.script.empty())
    {
        throw std::invalid_argument("Missing Lua: " + id);
    }
    std::string text;
    if (spec.draftSource)
    {
        text = *spec.draftSource;
    }
    else
    {
        std::ifstream input(registry.ScriptPath(spec), std::ios::binary);
        if (!input)
        {
            throw std::runtime_error("Cannot read " + spec.script);
        }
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
        // 標準 Utility は複製先でも共通のルートを参照する。ローカルの補助関数だけを展開する。
        if (!module.starts_with("ToyKit.Utilities.") && ValidId(module))
        {
            const auto body = ReadScript(project.game, module + ".lua");
            text.replace(pos, line.size() - pos, " = (function()\n" + body + "\nend)()");
        }
    }
    return Add(project, name, std::move(spec), std::move(text));
}

void BehaviorDraft::Edit(const std::string& id, Spec spec, const std::string& original, const std::string& source)
{
    if (spec.preset || spec.script.empty())
    {
        throw std::invalid_argument("Read-only Behavior: " + id);
    }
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
    Json data{{"version", 1}, {"id", id},
              {"requiredActions", spec.requiredActions}, {"defaults", spec.defaults}};
    if (!spec.description.empty())
    {
        data["description"] = spec.description;
    }
    if (!spec.parameterSchema.empty())
    {
        data["parameterSchema"] = spec.parameterSchema;
    }
    for (const auto& [key, f] : spec.fields)
    {
        data["fields"][key] = {{"label", f.label}, {"unit", f.unit}, {"min", f.min},
                               {"max", f.max}, {"step", f.step}};
    }
    return data;
}
} // namespace

// 共有中の振る舞いを必要に応じて複製し、参照先から順に保存する。途中で失敗した場合は作成・更新したファイルの復元を試みる。
void BehaviorDraft::Save(const Project& project, CharacterDesc& actor, rt::StateGraph graph,
                         const std::string& baseline, const std::string& newGraph,
                         const fs::path& characterDirectory, bool overwriteCharacter,
                         std::optional<bool> expectedNative) const
{
    const auto scriptsDir = project.game / toy::kit::character::BehaviorDirectory;
    const auto studio = project.game / "KitGear";
    BehaviorIndex index;
    index.Refresh(project);
    const bool fresh = baseline.empty();
    const bool native = index.nativeOnly.contains(graph.id);
    if (expectedNative && native != *expectedNative)
    {
        throw std::runtime_error("State Graph source changed externally: " + graph.id);
    }
    const bool assigned = index.assignments.contains(actor.id);
    if (assigned && (index.Id(actor) != graph.id || fresh))
    {
        throw std::runtime_error("C++ の AssignTo でステートマシンが固定されています。");
    }
    if (native && !fresh && (!newGraph.empty() || !characterDirectory.empty() || graph.id != index.Id(actor)))
    {
        throw std::runtime_error("C++ 原本を複製・変更できません。");
    }
    if (!ValidId(actor.id))
    {
        throw std::invalid_argument("Invalid character ID");
    }
    const auto overrides = studio / "BehaviorOverrides" / (actor.id + ".json");
    if (!fresh)
    {
        const auto& original = index.definitions.at(graph.id);
        const auto current = native ? rt::ApplyOverrides(original, overrides) : original;
        if (rt::DefinitionJson(current) != baseline)
        {
            throw std::runtime_error("State Graph changed externally: " + graph.id);
        }
        if (native)
        {
            rt::BehaviorOverrides(original, graph); // Reject structural edits before publishing Lua.
        }
    }

    auto data = actor;
    auto pending = *this;
    auto registry = rt::CharacterRegistry::ForProject(project.game, data);
    for (const auto& [id, text] : originals)
    {
        const auto& spec = registry.behaviors.at(id);
        if (spec.requiredActions != originalActions.at(id))
        {
            throw std::runtime_error("Action declaration changed externally: " + id);
        }
        if (spec.script != scripts.at(id).script || ReadScript(project.game, spec.script) != text)
        {
            throw std::runtime_error("Lua changed externally: " + id);
        }
    }
    for (auto& [id, spec] : pending.scripts)
    {
        spec.requiredActions = ScanActions(*spec.draftSource).ids;
    }
    pending.Apply(registry);
    const auto& owners = index.users[graph.id];
    const bool foreign = std::ranges::any_of(owners, [&](const auto& id) { return id != data.id; });
    const bool fork = fresh || (!native && foreign) || !newGraph.empty() || !characterDirectory.empty();
    if (fork)
    {
        const auto base = newGraph.empty() ? data.id : newGraph;
        if (!ValidId(base))
        {
            throw std::invalid_argument("Invalid graph name");
        }
        graph.id = base;
        if (newGraph.empty())
        {
            for (int n = 2; index.definitions.contains(graph.id); ++n)
            {
                graph.id = base + std::to_string(n);
            }
        }
        if (index.definitions.contains(graph.id))
        {
            throw std::runtime_error("Graph already exists: " + graph.id);
        }
    }
    data.stateGraph = graph.id;
    std::set<std::string> otherFiles;
    for (const auto& [id, other] : index.definitions)
    {
        if (id != graph.id)
        {
            for (const auto& row : other.states)
            {
                if (row.implementation == "Lua" && registry.behaviors.contains(row.behavior))
                {
                    otherFiles.insert(registry.behaviors.at(row.behavior).script);
                }
            }
        }
    }

    for (const auto& [owner, other] : index.personal)
    {
        if (owner != actor.id)
        {
            for (const auto& row : other.states)
            {
                if (row.implementation == "Lua" && registry.behaviors.contains(row.behavior))
                {
                    otherFiles.insert(registry.behaviors.at(row.behavior).script);
                }
            }
        }
    }

    std::set<std::string> used;
    for (auto& row : graph.states)
    {
        if (row.implementation != "Lua")
        {
            continue;
        }
        const auto& spec = registry.behaviors.at(row.behavior);
        if (spec.preset)
        {
            continue;
        }
        const bool staged = scripts.contains(row.behavior) && !originals.contains(row.behavior);
        // Only an actor's own Designer declaration can be edited in place.
        // Code-registered scripts have no JSON and may be shared by several graphs.
        bool copyOnEdit = false;
        if (originals.contains(row.behavior))
        {
            const auto manifest = (scriptsDir / spec.script).replace_extension(".json");
            copyOnEdit = !spec.script.starts_with(actor.id + "_") || !fs::is_regular_file(manifest) ||
                         !Json::parse(std::ifstream(manifest)).contains("requiredActions");
        }
        if (!staged && (fork || otherFiles.contains(spec.script) || copyOnEdit))
        {
            const auto name = pending.Name(project, data.id + "_" + row.id);
            row.behavior = pending.Copy(project, name, registry, row.behavior);
        }
        used.insert(row.behavior);
    }
    for (const auto& [id, spec] : pending.scripts)
    {
        if (!scripts.contains(id) && !registry.behaviors.emplace(id, spec).second)
        {
            throw std::runtime_error("Behavior ID already exists: " + id);
        }
    }
    registry.Validate(data, graph);
    for (const auto& id : used)
    {
        if (const auto it = pending.scripts.find(id); it != pending.scripts.end())
        {
            const auto& source = *it->second.draftSource;
            if (auto error = toy::kit::LuaEngine::CheckSyntax(source); !error.empty())
            {
                throw std::runtime_error(id + ": " + error);
            }
            const auto usage = ScanActions(source);
            if (!usage.dynamicLines.empty() && !usage.annotated)
            {
                throw std::runtime_error(id + " L" + std::to_string(usage.dynamicLines.front()) +
                                         ": 動的な Action の候補を -- @action ID で指定してください。");
            }
        }
    }

    // Publish dependencies first. The graph or the character reference is the last write.
    std::vector<fs::path> created;
    std::vector<std::string> replaced;
    std::map<fs::path, std::string> declarations;
    try
    {
        for (const auto& id : used)
        {
            if (!pending.scripts.contains(id))
            {
                continue;
            }
            const auto& spec = pending.scripts.at(id);
            if (originals.contains(id))
            {
                SaveScript(project.game, spec.script, *spec.draftSource, &originals.at(id));
                replaced.push_back(id);
                if (spec.requiredActions != originalActions.at(id))
                {
                    const auto file = (scriptsDir / spec.script).replace_extension(".json");
                    std::ifstream in(file, std::ios::binary);
                    std::string bytes{std::istreambuf_iterator<char>(in), {}};
                    auto json = Json::parse(bytes);
                    if (json.at("requiredActions") != originalActions.at(id) || json.at("id") != id)
                    {
                        throw std::runtime_error("Declaration changed externally: " + id);
                    }
                    json["requiredActions"] = spec.requiredActions;
                    WriteText(file, json.dump(2) + "\n", true);
                    declarations.emplace(file, std::move(bytes));
                }
                continue;
            }
            SaveScript(project.game, spec.script, *spec.draftSource, nullptr);
            created.push_back(scriptsDir / spec.script);
            const auto path = (scriptsDir / spec.script).replace_extension(".json");
            if (!JsonHelper::CreateNewFile(path, Declaration(id, spec)))
            {
                throw std::runtime_error("Cannot create " + path.string());
            }
            created.push_back(path);
        }
        index.Validate(project, data, graph);
        if (!characterDirectory.empty() && !fork)
        {
            throw std::logic_error("Saving a character and graph requires a new graph");
        }
        if (native && !fork)
        {
            const auto& original = index.definitions.at(graph.id);
            const auto patch = rt::BehaviorOverrides(original, graph);
            // 元のグラフと同じになったら差分ファイルを消し、以後の標準定義の変更に追従させる。
            if (rt::DefinitionJson(graph) == rt::DefinitionJson(original))
            {
                if (fs::exists(overrides))
                {
                    fs::remove(overrides);
                }
            }
            else
            {
                WriteText(overrides, patch, fs::exists(overrides));
            }
            return;
        }
        rt::WriteDefinition(studio / "StateGraphs", graph, !fork);
        if (fork)
        {
            created.push_back(studio / "StateGraphs" / (graph.id + ".json"));
        }
        if (!characterDirectory.empty())
        {
            toy::kit::character::SaveCharacter(characterDirectory, data, overwriteCharacter);
        }
    }
    catch (...)
    {
        std::string failed;
        // 参照元を先に取り除くため、作成した順序を逆にたどる。復元できなかったパスは最後にまとめて報告する。
        for (auto it = created.rbegin(); it != created.rend(); ++it)
        {
            std::error_code ec;
            fs::remove(*it, ec);
            if (ec)
            {
                failed += " " + it->string();
            }
        }
        for (const auto& [file, bytes] : declarations)
        {
            try
            {
                WriteText(file, bytes, true);
            }
            catch (...)
            {
                failed += " " + file.string();
            }
        }
        for (const auto& id : replaced)
        {
            const auto& spec = pending.scripts.at(id);
            try
            {
                SaveScript(project.game, spec.script, originals.at(id), &*spec.draftSource);
            }
            catch (...)
            {
                failed += " " + spec.script;
            }
        }
        if (!failed.empty())
        {
            throw std::runtime_error("Cannot restore:" + failed);
        }
        throw;
    }
    actor.stateGraph = graph.id;
}

std::vector<CharacterEntry> ListCharacters(const fs::path& directory)
{
    std::vector<CharacterEntry> entries;
    for (const auto& item : fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied))
    {
        const auto& file = item.path();
        if (file.extension() != ".json" || !item.is_regular_file())
        {
            continue;
        }
        auto label = Utf8(file.lexically_relative(directory).replace_extension());
        std::ifstream input(file);
        const auto data = Json::parse(input, nullptr, false);
        if (data.is_object() && data.contains("name") && data["name"].is_string())
        {
            const auto name = data["name"].get<std::string>();
            if (!name.empty() && name != label)
            {
                label += "    " + name;
            }
        }
        entries.push_back({file, label});
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    return entries;
}

// 選択した実ファイルを、キャラクター定義に保存する KitGear/Models または ToyKit/Models の論理パスに戻す。
// ファイルダイアログから直接選んだ場合も、解決後の拡張子と配置先をここで検査する。
std::string ModelPath(const fs::path& game, const fs::path& file)
{
    const toy::kit::GearPaths paths(game);
    using toy::kit::GearPaths;
    const auto model = fs::canonical(file);
    const auto ext = StringUtil::ToLower(Utf8(model.extension()));
    if (ext != ".gltf" && ext != ".glb")
    {
        throw std::runtime_error("glTF または GLB 形式のモデルを指定してください。");
    }
    if (fs::is_regular_file(model))
    {
        for (const auto* mount : {GearPaths::Root, GearPaths::Standard})
        {
            const auto prefix = fs::path(mount) / GearPaths::Models;
            const auto root = paths.Resolve(prefix);
            if (!fs::is_directory(root))
            {
                continue;
            }
            const auto relative = model.lexically_relative(fs::canonical(root));
            if (!relative.empty() && *relative.begin() != "..")
            {
                return Utf8(prefix / relative);
            }
        }
    }
    throw std::runtime_error("ゲームまたは ToyKit の Models 内にあるモデルを指定してください。");
}

int FindClip(const std::vector<std::string>& clips, const std::string& name)
{
    auto lower = [](std::string text)
    {
        for (auto& c : text)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return text;
    };
    const auto wanted = lower(name);
    for (std::size_t i = 0; i < clips.size(); ++i)
    {
        if (lower(clips[i]) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    for (std::size_t i = 0; i < clips.size(); ++i)
    {
        if (lower(clips[i].substr(clips[i].rfind('|') + 1)) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}
void BehaviorIndex::Validate(const Project& project, const CharacterDesc& c, const rt::StateGraph& d) const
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
            {
                throw std::runtime_error(state.id + ": missing " + script);
            }
        }
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(c.id + " / " + d.id + ": " + e.what());
    }
}

void BehaviorIndex::Refresh(const Project& project)
{
    *this = {};
    const auto dir = project.game / "KitGear/StateGraphs";
    std::set<std::string> found;
    const auto files = fs::is_directory(dir) ? fs::recursive_directory_iterator(dir) : fs::recursive_directory_iterator{};
    for (const auto& file : files)
    {
        if (file.path().extension() != ".json")
        {
            continue;
        }
        const auto id = Utf8(file.path().stem());
        if (!found.insert(id).second)
        {
            issues.push_back("Duplicate behavior ID: " + id);
        }
        if (file.path().parent_path() != dir)
        {
            issues.push_back("Expected StateGraphs/" + id + ".json: " + Utf8(file.path()));
            continue;
        }
        try
        {
            definitions.emplace(id, rt::ReadDefinition(file.path()));
        }
        catch (const std::exception& e)
        {
            issues.push_back(id + ": " + e.what());
        }
    }
    // 同名 JSON があっても C++ が構造を所有する。
    try
    {
        const auto registry = rt::CharacterRegistry::ForProject(project.game, {});
        status = registry.status;
        assignments = registry.assignments;
        for (const auto& [id, graph] : registry.nativeGraphs)
        {
            if (found.contains(id))
            {
                issues.push_back(id + ": C++ 原本と同名の StateGraphs JSON は使用されません。");
            }
            definitions.insert_or_assign(id, graph);
            nativeOnly.insert(id);
        }
    }
    catch (const std::exception& e)
    {
        issues.push_back(e.what());
    }
    if (!fs::is_directory(project.Characters()))
    {
        return;
    }
    for (const auto& entry : ListCharacters(project.Characters()))
    {
        try
        {
            auto c = toy::kit::character::ReadCharacter(entry.file);
            if (entry.file.stem() != c.id || !characters.emplace(c.id, c).second)
            {
                throw std::runtime_error("Duplicate or mismatched character ID: " + c.id);
            }
            const auto& id = Id(c);
            if (c.role == CharacterRole::None && id.empty())
            {
                continue; // 編集用の定義は行動グラフの割り当て前でも保存できる。
            }
            users[id].push_back(c.id);
            if (!definitions.contains(id))
            {
                throw std::runtime_error(c.id + ": missing State Machine " + id);
            }
            if (nativeOnly.contains(id))
            {
                personal.emplace(c.id, rt::ApplyOverrides(definitions.at(id),
                                                          project.game / "KitGear/BehaviorOverrides" / (c.id + ".json")));
            }
            Validate(project, c, Effective(c));
        }
        catch (const std::exception& e)
        {
            issues.push_back(Utf8(entry.file.filename()) + ": " + e.what());
        }
    }
}

void BehaviorIndex::Save(const Project& project, const rt::StateGraph& d, bool overwrite)
{
    Refresh(project);
    if (nativeOnly.contains(d.id))
    {
        throw std::runtime_error("C++ StateGraph is read-only: " + d.id);
    }
    if (overwrite != definitions.contains(d.id))
    {
        throw std::runtime_error("Definition changed or duplicate ID: " + d.id);
    }
    for (const auto& id : users[d.id])
    {
        Validate(project, characters.at(id), d);
    }
    rt::WriteDefinition(project.game / "KitGear/StateGraphs", d, overwrite);
    Refresh(project);
}

} // namespace character_designer
