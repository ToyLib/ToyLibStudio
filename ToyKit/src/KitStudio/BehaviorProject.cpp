#include "KitStudio/BehaviorProject.h"
#include "KitStudio/JsonDocument.h"
#include "KitStudio/WriteText.h"
#include "KitCharacter/CharacterFile.h"
#include <fstream>
#include <stdexcept>

namespace toy::kit::runtime {
namespace fs = std::filesystem;
namespace {
fs::path Script(const fs::path& game, const std::string& script)
{
    const auto path = character::BehaviorScriptPath(game, script);
    if (path.empty() || script.starts_with(character::GameBehaviorPrefix))
        throw std::invalid_argument("Invalid editable script: " + script);
    return path;
}

std::string Read(const fs::path& path)
{
    if (!fs::is_regular_file(fs::symlink_status(path))) throw std::runtime_error("Invalid file: " + path.string());
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), {}};
}

// 他の編集が入ったファイルは巻き戻さず、呼び出し元へ報告する。
struct Change
{
    fs::path file;
    std::optional<std::string> before;
    std::string written;
};
} // namespace

std::string ReadLuaSource(const fs::path& file)
{
    if (file.extension() != ".lua") throw std::invalid_argument("Invalid Lua path: " + file.string());
    auto text = Read(file);
    if (text.find('\0') != std::string::npos) throw std::runtime_error("Expected a text file.");
    return text;
}

std::string ReadScript(const fs::path& game, const std::string& script)
{
    return ReadLuaSource(character::BehaviorScriptPath(game, script));
}

void SaveScript(const fs::path& game, const std::string& script, const std::string& source,
                const std::string* original)
{
    const auto file = character::BehaviorScriptPath(game, script);
    if (file.empty()) throw std::runtime_error("Invalid script path.");
    if (original && Read(file) != *original)
        throw std::runtime_error("Lua changed externally: " + script);
    WriteText(file, source, original != nullptr);
}

BehaviorCatalog BehaviorProject::Scan() const
{
    const auto dir = game / "KitGear/StateGraphs";
    BehaviorCatalog result;
    const auto files = fs::is_directory(dir) ? fs::recursive_directory_iterator(dir) : fs::recursive_directory_iterator{};
    for (const auto& file : files)
    {
        if (file.path().extension() != ".json")
        {
            continue;
        }
        const auto stem = file.path().stem().u8string();
        const std::string id(stem.begin(), stem.end());
        if (!result.found.insert(id).second)
        {
            result.issues.push_back("Duplicate behavior ID: " + id);
        }
        if (file.path().parent_path() != dir)
        {
            result.issues.push_back("Expected StateGraphs/" + id + ".json: " + file.path().string());
            continue;
        }
        try
        {
            result.definitions.emplace(id, ReadDefinition(file.path()));
        }
        catch (const std::exception& e)
        {
            result.issues.push_back(id + ": " + e.what());
        }
    }
    return result;
}

bool BehaviorProject::NameAvailable(const std::string& name) const
{
    if (!character::ValidId(name)) return false;
    auto file = Script(game, name + ".lua");
    return !fs::exists(file) && !fs::exists(file.replace_extension(".json"));
}

bool BehaviorProject::CanEditDeclaration(const std::string& script) const
{
    if (script.starts_with(character::GameBehaviorPrefix)) return false;
    const auto path = Script(game, script).replace_extension(".json");
    return fs::is_regular_file(fs::symlink_status(path)) && !BehaviorDeclaration::Load(path).inherits;
}

fs::path BehaviorProject::Overrides(const std::string& actorId) const
{
    if (!character::ValidId(actorId)) throw std::invalid_argument("Invalid character ID");
    return game / "KitGear/BehaviorOverrides" / (actorId + ".json");
}

StateGraph BehaviorProject::Effective(const StateGraph& original, const std::string& actorId) const
{
    return ApplyOverrides(original, Overrides(actorId));
}

void BehaviorProject::SaveGraph(const StateGraph& graph, const StateGraph* original) const
{
    WriteDefinition(game / "KitGear/StateGraphs", graph, original);
}

void BehaviorProject::Save(const BehaviorSave& save, const std::function<void()>& validate) const
{
    const auto& graph = save.graph;
    const auto& actor = save.actor;
    const auto overrides = Overrides(actor.id);
    std::optional<std::string> overrideSource;
    std::string patch;
    if (save.nativeBaseline)
    {
        if (!save.original || !save.characterDirectory.empty())
            throw std::invalid_argument("Invalid native graph save");
        if (fs::exists(overrides)) overrideSource = Read(overrides);
        if (Effective(*save.original, actor.id) != *save.nativeBaseline)
            throw std::runtime_error("Overrides changed externally: " + graph.id);
        patch = BehaviorOverrides(*save.original, graph);
    }
    if (save.original && !save.characterDirectory.empty())
        throw std::logic_error("Saving a character and graph requires a new graph");

    std::vector<Change> changes;
    changes.reserve(save.edits.size() * 2 + 1);
    try
    {
        for (const auto& edit : save.edits)
        {
            const auto& id = edit.declaration.id;
            const auto& spec = edit.declaration.spec;
            if (!spec.draftSource) throw std::invalid_argument("Missing Lua source: " + id);
            const auto lua = Script(game, spec.script);
            auto file = lua;
            file.replace_extension(".json");
            SaveScript(game, spec.script, *spec.draftSource, edit.original ? &edit.original->source : nullptr);
            changes.push_back({lua, edit.original ? std::optional{edit.original->source} : std::nullopt, *spec.draftSource});

            if (edit.original && spec.requiredActions == edit.original->actions) continue;
            std::optional<std::string> source;
            if (edit.original) source = Read(file);
            const auto before = source;
            auto output = source ? BehaviorDeclaration::UpdateActions(*source, id, edit.original->actions, spec.requiredActions)
                                 : edit.declaration.ToJson();
            SaveJsonDocument(file, source, std::move(output), true);
            changes.push_back({file, before, Read(file)});
        }
        validate();
        if (save.nativeBaseline)
        {
            if (graph != *save.original)
                SaveJsonDocument(overrides, overrideSource, std::move(patch), true);
            else if (overrideSource)
            {
                if (Read(overrides) != *overrideSource)
                    throw std::runtime_error("Overrides changed externally: " + graph.id);
                fs::remove(overrides);
            }
            return;
        }
        SaveGraph(graph, save.original);
        if (!save.characterDirectory.empty())
        {
            const auto file = game / "KitGear/StateGraphs" / (graph.id + ".json");
            changes.push_back({file, std::nullopt, Read(file)});
            character::SaveCharacter(save.characterDirectory, actor, save.originalCharacter);
        }
    }
    catch (...)
    {
        std::string failed;
        for (auto it = changes.rbegin(); it != changes.rend(); ++it)
        {
            try
            {
                if (Read(it->file) != it->written) failed += " " + it->file.string();
                else if (it->before) WriteText(it->file, *it->before, true);
                else fs::remove(it->file);
            }
            catch (...)
            {
                failed += " " + it->file.string();
            }
        }
        if (!failed.empty()) throw std::runtime_error("Cannot restore:" + failed);
        throw;
    }
}
} // namespace toy::kit::runtime
