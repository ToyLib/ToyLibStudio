#pragma once
#include "KitCharacter/CharacterBehavior.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include <any>

namespace toy { class AssetManager; }

namespace toy::kit::runtime {

class CharacterDefinitions;
class CharacterRuntime;
struct AbilityResource;

struct CharacterRegistry
{
    struct Field
    {
        std::string label, unit;
        float min, max, step;
    };
    struct BehaviorSpec
    {
        std::vector<std::string> requiredActions;
        std::function<std::unique_ptr<Behavior>(const character::BehaviorArgs&)> create;
        std::string script{};
        character::BehaviorArgs defaults{};
        bool catalogOnly = false;
        bool preset = false;
        std::string description{};
        std::map<std::string, Field> fields{};
        std::optional<std::string> draftSource{};
        std::string parameterSchema{}; // Shared by presets and their editable copies.
        // 標準 Lua の検索・表示用。StateGraph は引き続き Behavior ID だけを参照する。
        struct LibraryInfo
        {
            std::string displayName, category, requirements;
            std::vector<std::string> tags;
        };
        LibraryInfo library{};

        struct Issue { std::string key, message; };
        character::BehaviorArgs Resolve(const character::BehaviorArgs& overrides) const;
        std::optional<Issue> ParameterIssue(const character::BehaviorArgs& overrides) const;
    };
    std::function<void(const std::string&, ActionResult, const char*)> onResult{};
    std::map<std::string, ActionHandler> services;
    void RegisterAction(ActionSpec spec);
    void RegisterSkills(const CharacterDesc& data);
    template<class T>
    void RegisterBehavior(const std::string& id, std::vector<std::string> required)
    {
        BehaviorSpec spec{std::move(required), [](const auto&) { return std::make_unique<T>(); }};
        if (id.empty() || !behaviors.emplace(id, std::move(spec)).second)
        {
            throw std::invalid_argument("Invalid or duplicate Behavior " + id);
        }
    }
    // Bind per-body services only when instantiating the graph. Catalogs stay inert.
    struct Resident
    {
        std::any state;
        std::function<void(float)> update;
    };
    using Bind = std::function<Resident(CharacterRegistry&, Application*, Character&, const CharacterDesc&)>;
    CharacterStatusRules status;
    std::vector<Bind> binders;
    bool standardInstalled = false;
    using ResourceReader = std::weak_ptr<const AbilityResource> (*)(const CharacterRuntime&, const std::string&);
    ResourceReader readResource = nullptr;
    using Module = void (*)(CharacterRegistry&);
    static bool Link(const std::string& game, void (*load)());
    static void AddModule(const std::string& game, Module module);
    // 本編は作品がマウントした入力だけを使い、Generated は参照しない。
    static CharacterRegistry ForRuntime(const AssetManager& assets, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});
    // 制作時のみ Generated の照合と未リンク API の復元を行う。
    static CharacterRegistry ForProject(const std::filesystem::path& game, const CharacterDesc& data,
                                         std::shared_ptr<CharacterDefinitions> definitions = {});
    std::shared_ptr<CharacterDefinitions> definitions;
    std::filesystem::path gameRoot;
    LuaLog* console = nullptr;
    bool offline = false;
    std::string catalogStatus;
    // 登録入口はあるが CharacterModule がない作品だけを自動生成から除外する。
    static std::optional<CharacterRegistry> TryCatalog(const std::string& game);
    static CharacterRegistry Catalog(const std::string& game);
    std::string Metadata(const std::string& game) const;
    std::string LuaAnnotations() const;
    std::filesystem::path ScriptPath(const BehaviorSpec& spec) const;
    std::unique_ptr<Behavior> Create(const character::StateDefinition& row, const std::string& actor) const;
    void Standard(const CharacterDesc& data);
    void CombatActions(const CharacterDesc& data);
    // Empty when the graph needs no implementation from an unlinked game.
    using ActionUsers = std::map<std::string, std::vector<std::string>>;
    ActionUsers CollectActionUsers(const StateGraph& definition) const;
    std::string UnlinkedDependency(const StateGraph& definition) const;
    static const std::map<std::string, BehaviorSpec>& StandardSchemas();
    const BehaviorSpec& StateParameters(const character::StateDefinition& row) const;
    character::BehaviorArgs ResolveParameters(const character::StateDefinition& row) const;
    character::CompanionDesc CompanionDistances(const StateGraph& definition) const;
    void Validate(const CharacterDesc& data, const StateGraph& definition) const;
    std::map<std::string, std::string> assignments;
    std::string GraphId(const CharacterDesc& data) const;
    std::map<std::string, StateGraph> nativeGraphs;
    std::map<std::string, BehaviorSpec> behaviors;
    std::map<std::string, Condition> conditions;
    std::map<std::string, ActionSpec> actions;

private:
    void MovementActions(const CharacterDesc& data);
    void CombatMovementActions(const CharacterDesc& data);
    void LoadScripts(const std::filesystem::path& root, bool studio);
};

// ゲーム固有の Lua 宣言。requiredActions を省略した宣言は登録済みの定義を継承する。
struct BehaviorDeclaration
{
    std::string id;
    CharacterRegistry::BehaviorSpec spec;
    bool inherits = false;

    static BehaviorDeclaration Parse(const std::string& source);
    static BehaviorDeclaration Load(const std::filesystem::path& file);
    std::string ToJson() const;
    // 外部で変更された他の項目を保持し、アクション一覧だけを更新する。
    static std::string UpdateActions(const std::string& source, const std::string& expectedId,
                                     const std::vector<std::string>& original,
                                     const std::vector<std::string>& actions);
};

// One snapshot per scene. Refresh invalidates definitions for future spawns only.
// Never cache native handlers, actor bindings, Lua VMs or mutable editor drafts.
class CharacterDefinitions
{
public:
    void Clear() { scripts.clear(); verified.clear(); graphs.clear(); }
    const StateGraph& Graph(const std::filesystem::path& file,
                            const StateGraph* native = nullptr);

private:
    friend struct CharacterRegistry;
    using Scripts = std::map<std::string, BehaviorDeclaration>;
    static Scripts ReadScripts(const std::filesystem::path& root, bool studio);
    std::map<std::pair<std::filesystem::path, bool>, Scripts> scripts;
    std::set<std::filesystem::path> verified;
    std::map<std::filesystem::path, StateGraph> graphs;
};

} // namespace toy::kit::runtime
