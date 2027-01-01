#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "BehaviorCatalog.h"
#include "KitCharacter/Behavior/BehaviorContextAPI.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "PresetBehaviors.h"
#include "Utils/JsonHelper.h"
#include "../../CharacterProfile.h"
#include "../../JsonKeys.h"
#include <fstream>

namespace toy::kit::runtime {
namespace {
using Json = nlohmann::json;

void ReadFields(const Json& json, CharacterRegistry::BehaviorSpec& spec)
{
    if (json.contains("signalSlots"))
    {
        json.at("signalSlots").get_to(spec.signalSlots);
        for (const auto& [name, label] : spec.signalSlots)
        {
            if (name.empty() || label.empty())
            {
                throw std::invalid_argument("Invalid Signal slot: " + name);
            }
        }
    }
    if (json.contains("actionSlots"))
    {
        const auto& slots = json.at("actionSlots").get_ref<const Json::object_t&>();
        for (const auto& [name, field] : slots)
        {
            toy::kit::detail::CheckKeys(field, {"label", "preset", "default", "required", "motionForm"});
            CharacterRegistry::ActionSlot slot{field.at("label"), field.at("preset"),
                                               field.value("default", ""), field.value("required", true)};
            if (field.contains("motionForm"))
            {
                using Form = CharacterRegistry::ActionSlot::MotionForm;
                const auto form = field.at("motionForm").get<std::string>();
                if (form != "Dynamic" && form != "Single")
                {
                    throw std::invalid_argument("Invalid motionForm: " + name);
                }
                slot.motionForm = form == "Dynamic" ? Form::Dynamic : Form::Single;
            }
            if (name.empty() || !slot.Valid())
            {
                throw std::invalid_argument("Invalid Action slot: " + name);
            }
            spec.actionSlots.emplace(name, std::move(slot));
        }
    }
    spec.description = json.value("description", "");
    if (!json.contains("fields"))
    {
        return;
    }
    for (const auto& [key, item] : json.at("fields").items())
    {
        CharacterRegistry::Field field{item.at("label"), item.value("unit", ""),
                                       item.at("min"), item.at("max"), item.at("step")};
        if (!spec.defaults.contains(key) || !std::isfinite(field.min) || !std::isfinite(field.max) ||
            !std::isfinite(field.step) || field.step <= 0 || field.min < 0 ||
            !(field.min <= spec.defaults.at(key) && spec.defaults.at(key) <= field.max))
        {
            throw std::invalid_argument("Invalid parameter range: " + key);
        }
        spec.fields.emplace(key, std::move(field));
    }
}

BehaviorDeclaration DecodeDeclaration(const Json& json)
{
    BehaviorDeclaration declaration;
    auto& id = declaration.id;
    json.at("id").get_to(id);
    if (id.starts_with("ToyKit.Preset.") || json.at("version") != 1 || id.empty() || json.contains("script"))
    {
        throw std::invalid_argument("Invalid Lua behavior " + id);
    }

    declaration.inherits = !json.contains("requiredActions");
    if (declaration.inherits)
    {
        if (json.contains("defaults"))
        {
            throw std::invalid_argument("Missing Behavior spec " + id);
        }
        return declaration;
    }
    auto& spec = declaration.spec;
    json.at("requiredActions").get_to(spec.requiredActions);
    spec.defaults = json.value("defaults", character::BehaviorArgs{});
    ReadFields(json, spec);
    spec.parameterSchema = json.value("parameterSchema", "");
    for (const auto& [key, value] : spec.defaults)
    {
        if (key.empty() || !std::isfinite(value) || value < 0)
        {
            throw std::invalid_argument("Invalid default " + id + "." + key);
        }
    }
    return declaration;
}

Json BehaviorFields(const std::string& id, const CharacterRegistry::BehaviorSpec& spec)
{
    Json data{{"id", id}, {"requiredActions", spec.requiredActions}, {"defaults", spec.defaults}};
    if (!spec.signalSlots.empty())
    {
        data["signalSlots"] = spec.signalSlots;
    }
    for (const auto& [name, slot] : spec.actionSlots)
    {
        data["actionSlots"][name] = {{"label", slot.label}, {"preset", slot.preset},
                                     {"default", slot.defaultId}, {"required", slot.required}};
        using Form = CharacterRegistry::ActionSlot::MotionForm;
        if (slot.motionForm != Form::Any)
        {
            data["actionSlots"][name]["motionForm"] = slot.motionForm == Form::Dynamic ? "Dynamic" : "Single";
        }
    }
    if (!spec.description.empty())
    {
        data["description"] = spec.description;
    }
    for (const auto& [key, field] : spec.fields)
    {
        data["fields"][key] = {{"label", field.label}, {"unit", field.unit}, {"min", field.min},
                               {"max", field.max}, {"step", field.step}};
    }
    return data;
}
} // namespace

BehaviorDeclaration ParseBehaviorDeclaration(const std::string& source)
{
    return DecodeDeclaration(Json::parse(source));
}

BehaviorDeclaration LoadBehaviorDeclaration(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    if (!stream)
    {
        throw std::runtime_error("Cannot read " + file.string());
    }
    return DecodeDeclaration(Json::parse(stream));
}

std::string BehaviorDeclarationJson(const BehaviorDeclaration& declaration)
{
    const auto& [id, spec, inherits] = declaration;
    Json data = inherits ? Json{{"id", id}} : BehaviorFields(id, spec);
    data["version"] = 1;
    if (!inherits && !spec.parameterSchema.empty())
    {
        data["parameterSchema"] = spec.parameterSchema;
    }
    DecodeDeclaration(data);
    return data.dump(2) + "\n";
}

std::string UpdateBehaviorActions(const std::string& source, const std::string& expectedId,
                                               const std::vector<std::string>& original,
                                               const std::vector<std::string>& actions)
{
    auto json = Json::parse(source);
    const auto current = DecodeDeclaration(json);
    if (current.inherits || current.id != expectedId || current.spec.requiredActions != original)
    {
        throw std::runtime_error("Declaration changed externally: " + expectedId);
    }
    json["requiredActions"] = actions;
    return json.dump(2) + "\n";
}

// プロジェクトで定義されたスクリプトを読み込み、振る舞いの識別子から参照できるようにする。
std::map<std::string, BehaviorDeclaration> ReadBehaviorDeclarations(const DefinitionPaths& paths)
{
    TOY_PROFILE_SCOPE(declarations);
    std::map<std::string, BehaviorDeclaration> result;
    namespace fs = std::filesystem;
    const auto standard = paths.Resolve(DefinitionPaths::Standard);
    const auto presets = paths.Resolve(DefinitionPaths::StandardBehaviors());
    if (fs::is_directory(presets))
    {
        if (!DefinitionPaths::IsDirectoryPath(standard, presets))
        {
            throw std::invalid_argument("Invalid preset directory");
        }
        for (const auto& file : fs::directory_iterator(presets))
        {
            if (file.path().extension() != ".json")
            {
                continue;
            }
            const auto name = file.path().stem().string();
            const auto id = "ToyKit.Preset." + name;
            CharacterRegistry::BehaviorSpec spec;
            spec.preset = true;
            spec.parameterSchema = id;
            spec.script = DefinitionPaths::LuaFile(name);
            const auto lua = paths.Source(DefinitionPaths::StandardBehaviors() / spec.script);
            if (!DefinitionPaths::ValidId(name) || file.is_symlink() || !file.is_regular_file() ||
                fs::is_symlink(lua) || !fs::is_regular_file(lua) || result.contains(id))
            {
                throw std::invalid_argument("Invalid or duplicate preset " + id);
            }
            std::ifstream in(file.path());
            const auto json = Json::parse(in);
            if (json.at("version") != 1 || json.at("id") != id || json.contains("script"))
            {
                throw std::invalid_argument("Invalid preset " + id);
            }
            if (json.value("native", false))
            {
                spec.create = NativePreset(id);
                if (!spec.create)
                {
                    throw std::invalid_argument("Missing C++ preset " + id);
                }
            }
            if (json.contains("requiredActions") || !json.contains("actionSlots"))
            {
                throw std::invalid_argument("Expected actionSlots in " + id);
            }
            spec.defaults = json.value("defaults", character::BehaviorArgs{});
            spec.library.displayName = json.value("displayName", "");
            spec.library.category = json.value("category", "");
            spec.library.requirements = json.value("requirements", "");
            spec.library.tags = json.value("tags", std::vector<std::string>{});
            ReadFields(json, spec);
            if (spec.fields.size() != spec.defaults.size())
            {
                throw std::invalid_argument("Missing preset fields " + id);
            }
            result.emplace(id, BehaviorDeclaration{id, std::move(spec)});
        }
    }
    else
    {
        // 標準素材をマウントしない C++ 専用プロジェクトの巡回ステート。
        const std::string id = "ToyKit.Preset.Patrol";
        CharacterRegistry::BehaviorSpec spec;
        spec.preset = true;
        spec.parameterSchema = id;
        spec.create = NativePreset(id);
        spec.actionSlots = {{"idle", {"待機", "Idle", "ToyKit.Idle"}},
                            {"patrol", {"巡回", "Patrol", "ToyKit.Patrol"}}};
        result.emplace(id, BehaviorDeclaration{id, std::move(spec)});
    }
    if (paths.DataRoot().empty())
    {
        return result;
    }
    const auto dir = paths.SourceDirectory(DefinitionPaths::BehaviorScripts);
    if (!fs::is_directory(dir))
    {
        return result;
    }
    for (const auto& file : fs::directory_iterator(dir))
    {
        if (file.path().extension() != ".json")
        {
            continue;
        }
        const auto script = DefinitionPaths::LuaFile(file.path().stem().string());
        const auto lua = paths.BehaviorScript(script);
        if (file.is_symlink() || !file.is_regular_file() || lua.empty() || !fs::is_regular_file(lua))
        {
            throw std::invalid_argument("Invalid Lua behavior pair " + file.path().string());
        }
        auto declaration = LoadBehaviorDeclaration(file.path());
        declaration.spec.script = script;
        const auto id = declaration.id;
        if (!result.emplace(id, std::move(declaration)).second)
        {
            throw std::invalid_argument("Duplicate behavior spec " + id);
        }
    }
    return result;
}

CatalogResult ReadBehaviorCatalog(CharacterRegistry& registry, const DefinitionPaths& paths,
                         const std::filesystem::path& file, bool linked)
{
    if (file.empty() || !std::filesystem::exists(file))
    {
        return CatalogResult::Missing;
    }
    const auto name = paths.GameRoot().filename().string();
    std::ifstream input(file);
    const auto json = Json::parse(input);
    if (json.at("version") != 2 || json.at("game") != name)
    {
        throw std::invalid_argument("API version or game mismatch");
    }
    if (linked)
    {
        return json == Json::parse(CharacterAPIJson(CharacterRegistry::Catalog(name), name))
            ? CatalogResult::Verified : CatalogResult::Stale;
    }
    else
    {
        auto copy = registry;
        copy.offline = true;
        if (json.contains("stateGraphs"))
        {
            for (const auto& [id, graph] : json.at("stateGraphs").items())
            {
                copy.nativeGraphs.emplace(id, ParseDefinition(graph.dump(), id));
            }
        }
        if (json.contains("assignments"))
        {
            json.at("assignments").get_to(copy.assignments);
            for (const auto& [actor, id] : copy.assignments)
            {
                if (!character::ValidId(actor) || !copy.nativeGraphs.contains(id))
                {
                    throw std::invalid_argument("Invalid StateMachine assignment: " + actor);
                }
            }
        }
        for (const auto& a : json.at("actions"))
        {
            std::string id = a.at("id");
            if (a.at("standard").get<bool>())
            {
                continue;
            }
            ActionSpec spec{id, a.at("description"), {}, a.at("playerOnly"), a.at("requiresInput"),
                            a.at("service"), a.value("walkOffset", false)};
            spec.preset = a.at("preset").get<std::string>();
            spec.argument = a.at("argument").get<ActionArgument>();
            spec.catalogOnly = true;
            copy.presets.emplace(spec.preset, id);
            spec.catalogOngoing = a.value("ongoing", false);
            if (a.contains("channels"))
            {
                spec.policy = {a.at("channels").get<std::set<std::string>>(), a.at("priority"),
                               a.at("interruptible"), a.at("resumeOnPop"), a.at("cancelOnDamage"), a.at("duration")};
            }
            copy.actions.emplace(id, std::move(spec));
        }
        for (const auto& b : json.at("behaviors"))
        {
            std::string id = b.at("id");
            if (!id.starts_with("ToyKit."))
            {
                CharacterRegistry::BehaviorSpec spec{b.at("requiredActions"), {}, b.value("script", ""),
                                  b.at("defaults"), !b.value("luaOnly", false)};
                if ((!spec.catalogOnly || b.contains("script")) &&
                    paths.BehaviorScript(spec.script).empty())
                {
                    throw std::invalid_argument("Invalid Behavior script: " + id);
                }
                ReadFields(b, spec);
                copy.RegisterDefinition(id, std::move(spec));
            }
        }
        for (const auto& id : json.at("conditions"))
        {
            copy.conditions.emplace(id.get<std::string>(), Condition{});
        }
        registry = std::move(copy);
    }
    return CatalogResult::Imported;
}

std::string CharacterAPIJson(const CharacterRegistry& registry, const std::string& game)
{
    Json out{{"version", 2}, {"game", game}, {"actions", Json::array()}, {"behaviors", Json::array()},
             {"conditions", Json::array()}, {"hooks", {"onEnter","onSuspend","onResume","onExit","onInput","onTick"}}};
    for (const auto& create : registry.nativeCharacters)
    {
        const auto actor = create();
        auto& entry = out["nativeCharacters"][actor.id];
        if (!entry.is_null() || !character::ValidId(actor.id))
        {
            throw std::invalid_argument("Invalid native character " + actor.id);
        }
        entry["role"] = character::RoleNames[static_cast<int>(actor.role)];
        entry["actions"] = Json::array();
        for (const auto& binding : actor.actions)
        {
            entry["actions"].push_back(ActionId(binding));
        }
    }
    if (!registry.assignments.empty())
    {
        out["assignments"] = registry.assignments;
    }
    for (const auto& [id, graph] : registry.nativeGraphs)
    {
        out["stateGraphs"][id] = Json::parse(DefinitionJson(graph));
    }
    for (const auto& [id, spec] : registry.actions)
    {
        out["actions"].push_back({{"id", id}, {"description", spec.description}, {"playerOnly", spec.playerOnly},
            {"requiresInput", spec.requiresInput}, {"walkOffset", spec.walkOffset}, {"service", spec.service},
            {"preset", spec.preset}, {"argument", spec.argument}, {"standard", spec.source != ActionSource::Native},
            {"provider", id.substr(0, id.find('.'))}, {"ongoing", spec.Ongoing()}, {"channels", spec.policy.channels},
            {"priority", spec.policy.priority}, {"interruptible", spec.policy.interruptible},
            {"resumeOnPop", spec.policy.resumeOnPop}, {"cancelOnDamage", spec.policy.cancelOnDamage},
            {"duration", spec.policy.duration}});
    }
    for (const auto& [id, spec] : registry.behaviors)
    {
        if (spec.preset && !spec.script.empty())
        {
            continue;
        }
        Json entry = BehaviorFields(id, spec);
        if (!spec.preset && !spec.script.empty())
        {
            entry["script"] = spec.script;
            if (!spec.create && !spec.catalogOnly)
            {
                entry["luaOnly"] = true;
            }
        }
        if (spec.preset)
        {
            entry["preset"] = true;
        }
        out["behaviors"].push_back(std::move(entry));
    }
    for (const auto& [id, condition] : registry.conditions)
    {
        out["conditions"].push_back(id);
    }
    return out.dump(2) + "\n";
}

std::string BehaviorLuaAnnotations(const CharacterRegistry& registry)
{
    std::string text = "---@meta\n--- Generated by CharacterAPI\n---@alias ActionId\n";
    for (const auto& [id, spec] : registry.actions)
    {
        text += "---| " + Json(id).dump() + " # " + spec.description + "\n";
    }
    text += R"(---@alias ActionResult 'Started'|'Unavailable'|'Rejected'
---@class InputState
local Input = {}
---@param button string
---@return boolean
function Input:pressed(button) end
---True on the initial press and while held.
---@param button string
---@return boolean
function Input:down(button) end

---@class BehaviorContext
local Context = {}
)";
    for (const auto& method : BehaviorContextMethods())
    {
        text += method.annotations;
        text += "function Context:" + method.Signature() + " end\n";
    }
    return text + R"(
---@class StateBehavior
---@field onEnter? fun(self:table,ctx:BehaviorContext)
---@field onExit? fun(self:table,ctx:BehaviorContext)
---@field onSuspend? fun(self:table,ctx:BehaviorContext)
---@field onResume? fun(self:table,ctx:BehaviorContext)
---@field onInput? fun(self:table,ctx:BehaviorContext,input:InputState)
---@field onTick? fun(self:table,ctx:BehaviorContext,dt:number)
)";
}
} // namespace toy::kit::runtime
