#pragma once
#include "KitCharacter/Skills/SkillProjectiles.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "KitGameplay/Cooldown.h"
#include <any>
#include "KitGameplay/Interaction/Interaction.h"

namespace toy::kit::runtime {

class CharacterRuntime;
struct AbilityResource;

struct CastWave;
struct CastEffect
{
    std::string description;
    std::string projectile;
    std::function<bool(const CharacterDesc&, const CastDesc&)> accepts;
    std::function<void(Application*, Character&, bool)> warning;
    std::function<void(const CastWave&)> fire;
};

struct CharacterRegistry
{
    struct Field
    {
        std::string label, unit;
        float min, max, step;
    };
    struct ActionSlot
    {
        std::string label;
        std::string preset;
        std::string defaultId;
        bool required{true};
        enum class MotionForm { Any, Dynamic, Single };
        MotionForm motionForm{};
        bool Valid() const
        {
            return !label.empty() && !preset.empty() &&
                   (motionForm == MotionForm::Any || preset == "PlayMotion");
        }
        bool Accepts(const ActionSpec& action) const
        {
            return action.preset == preset &&
                (motionForm == MotionForm::Any ||
                 (motionForm == MotionForm::Dynamic && action.argument == ActionArgument::Motion) ||
                 (motionForm == MotionForm::Single && action.argument == ActionArgument::None && action.singlePlayback));
        }
        bool operator==(const ActionSlot&) const = default;
    };

    struct ResolvedActions
    {
        character::ActionBindings slots;
        std::vector<std::string> ids;
    };

    struct BehaviorSpec
    {
        std::vector<std::string> requiredActions;
        std::function<std::unique_ptr<Behavior>(const character::BehaviorArgs&)> create;
        std::string script{};
        character::BehaviorArgs defaults{};
        bool catalogOnly{};
        bool preset{};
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

        std::map<std::string, ActionSlot> actionSlots{};
        // 名前から表示名への対応。Self 通知はすべて任意。
        std::map<std::string, std::string> signalSlots{};
        bool UsesLeaderDistances() const;
        character::StateTuning ResolveTuning(const character::BehaviorArgs& args, float detectionDistance) const;
        // 一覧表示ではキャラクターごとの必須割り当てをまだ解決できない。
        std::vector<std::string> DefaultActionIds() const;
        ResolvedActions ResolveActions(const character::ActionBindings& overrides = {}) const;

        struct Issue { std::string key, message; };
        character::BehaviorArgs Resolve(const character::BehaviorArgs& overrides) const;
        std::optional<Issue> ParameterIssue(const character::BehaviorArgs& overrides) const;
    };
    std::function<void(const std::string&, ActionResult, const char*)> onResult{};
    std::map<std::string, ActionHandler> services;
    void BindInteractions(std::weak_ptr<InteractionList> interactions);
    using LeapWarning = std::function<void(const std::string&, TargetHandle, bool)>;
    LeapWarning onLeapWarning{};
    std::map<std::string, CastEffect> castEffects;
    SkillProjectiles castProjectiles;
    void RegisterAction(ActionSpec spec);
    void RegisterStandard(ActionSpec spec);
    void RegisterBinding(const std::string& id, const std::string& preset);
    std::map<std::string, std::string> presets; // プリセット名から標準の割り当て先を検索する。

    void RegisterBindings(const CharacterDesc& data);
    BehaviorSpec& RegisterDefinition(const std::string& id, BehaviorSpec spec);
    template<class T>
    void RegisterBehavior(const std::string& id, std::vector<std::string> required)
    {
        BehaviorSpec spec{std::move(required), [](const auto&) { return std::make_unique<T>(); }};
        RegisterDefinition(id, std::move(spec));
    }
    // 個体ごとのサービスはグラフの生成時にだけ接続し、カタログ作成時には接続しない。
    struct Resident
    {
        std::any state;
        std::function<void(float)> update;
    };
    // 個体のバインド時に設定する。true なら Change 後も高度制御を継続する。
    std::function<bool(const BehaviorContext&, const Transition&)> inheritFlight{};
    // 地上経路を使う仲間だけ個体バインドで指定する。正は進行方向の右側。
    std::optional<float> groundFollowOffset{};
    using Bind = std::function<Resident(CharacterRegistry&, Application*, Character&, const CharacterDesc&)>;
    CharacterStatusRules status;
    std::vector<Bind> binders;
    bool standardInstalled{};
    // 個体を生成するときに PlayerSkills が登録する。所有権は resident にある。
    std::map<std::string, std::weak_ptr<AbilityResource>> resources;
    // PlayerSkills の登録時に有効化し、個体生成前に参照を解決する。
    std::optional<SkillProjectiles> skillProjectiles;
    // 個体のバインド時に、作品側の離陸条件などと再使用待ちを共有できる。
    std::shared_ptr<Cooldown> projectileCooldown{};
    std::function<void()> onProjectileAttackStarted{};
    std::function<void(const std::string&, TargetHandle)> requestEffect;
    using Module = void (*)(CharacterRegistry&);
    static bool Link(const std::string& game, void (*load)());
    static void AddModule(const std::string& game, Module module);
    bool RegisterProject(const std::string& game, const CharacterDesc& data);
    LuaLog* console{};
    bool offline{};
    std::string catalogStatus;
    // 登録入口はあるが CharacterModule がない作品だけを自動生成から除外する。
    static std::optional<CharacterRegistry> TryCatalog(const std::string& game);
    static CharacterRegistry Catalog(const std::string& game);
    void Standard(const CharacterDesc& data);
    void CombatActions(const CharacterDesc& data);
    // グラフが未リンクの作品の実装に依存しなければ空になる。
    using ActionUsers = std::map<std::string, std::vector<std::string>>;
    ActionUsers CollectActionUsers(const StateGraph& definition) const;
    std::string UnlinkedDependency(const StateGraph& definition) const;
    static const std::map<std::string, BehaviorSpec>& StandardSchemas();
    const BehaviorSpec& StateParameters(const character::StateDefinition& row) const;
    character::BehaviorArgs ResolveParameters(const character::StateDefinition& row) const;
    character::CompanionDesc CompanionDistances(const StateGraph& definition) const;
    std::map<std::string, std::string> assignments;
    // JSON を持たないキャラクターの定義を API 出力時だけ取得する。
    std::vector<std::function<CharacterDesc()>> nativeCharacters;
    std::string GraphId(const CharacterDesc& data) const;
    std::map<std::string, StateGraph> nativeGraphs;
    std::map<std::string, BehaviorSpec> behaviors;
    std::map<std::string, Condition> conditions;
    std::map<std::string, ActionSpec> actions;
};

// ゲーム固有の Lua 宣言。requiredActions を省略した宣言は登録済みの定義を継承する。
struct BehaviorDeclaration
{
    std::string id;
    CharacterRegistry::BehaviorSpec spec;
    bool inherits{};
};

} // namespace toy::kit::runtime
