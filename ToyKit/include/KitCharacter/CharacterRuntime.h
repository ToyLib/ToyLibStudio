#pragma once
#include "KitBehavior/Agent.h"
#include "KitCharacter/CharacterFactory.h"
#include <algorithm>
#include <any>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

namespace toy::kit { class LuaLog; }
namespace toy::kit::runtime {

enum class Operation { Change, Push, Pop, Reset };
struct Transition
{
    Operation operation;
    std::string to;
    std::string reason{};
};

enum class Phase { Enter, Suspend, Resume, Exit };

// One instance per state. Suspended states keep their local data and clocks.
class CharacterStateMachine
{
public:
    using Notify = std::function<void(const std::string&, Phase)>;
    void Start(std::string initial, std::set<std::string> ids, Notify notify);
    bool Apply(const Transition& transition);
    void Advance(float dt) { frames.back().elapsed += dt; }
    void Stop();
    const std::string& Current() const { return frames.back().id; }
    float Elapsed() const { return frames.back().elapsed; }
    std::string ReturnTo() const { return frames.size() < 2 ? "" : frames[frames.size()-2].id; }
    std::vector<std::string> Stack() const
    {
        std::vector<std::string> ids;
        for (const auto& frame : frames) ids.push_back(frame.id);
        return ids;
    }
    size_t Depth() const { return frames.size(); }
private:
    struct Frame { std::string id; float elapsed = 0; };
    std::vector<Frame> frames;
    std::set<std::string> states;
    Notify notify;
};

struct Observation
{
    const Character& body;
    const Prefab* target;
    float elapsed;
    float delay = 3.f;
    bool dialogue = false;
    bool actionRunning = false;
    bool attacked = false;
    Vector3 home = Vector3::Zero;
    float detectionDistance = 37.5f, disengageDistance = 37.5f;
};

using Condition = std::function<bool(const Observation&)>;
struct Rule
{
    std::string from;
    Condition when;
    Transition request;
};

class RuleBasedAgent
{
public:
    std::vector<Rule> rules;
    std::optional<Transition> Decide(const std::string& current, const Observation& info) const;
};

enum class ActionResult { Started, Unavailable, Rejected };
struct WalkOffset
{
    float x = 0, z = 0, speed = 2;
    float stopDistance = -1; // use the character default when omitted
};
struct ActionRequest
{
    std::string id;
    const InputState* input = nullptr;
    const Prefab* target = nullptr;
    Vector3 home = Vector3::Zero;
    float dt = 0;
    WalkOffset offset{};
    const Prefab* leader = nullptr;
    const character::StateTuning* tuning = nullptr;
    const character::StateTuning& State() const
    {
        static const character::StateTuning defaults;
        return tuning ? *tuning : defaults;
    }
};
using ActionHandler = std::function<bool(Character&, const ActionRequest&)>;

using ActionHandle = std::int64_t; // 0 means there is no ongoing execution.
enum class ActionStatus { Unknown, Running, Suspended, Completed, Cancelled, Failed };
const char* StatusName(ActionStatus status);

struct ActionRun
{
    ActionHandle handle = 0;
    std::string owner, id;
    ActionStatus status = ActionStatus::Running;
    float elapsed = 0;
    std::string reason;
};

// One instance per accepted request. Only Start borrows the input/target.
class ActionInstance
{
public:
    virtual ~ActionInstance() = default;
    virtual void Start(Character&, const ActionRequest&) {}
    virtual bool TryStart(Character& body, const ActionRequest& request)
    {
        Start(body, request);
        return true;
    }
    virtual ActionStatus Update(Character&, float dt) = 0;
    // Return a declared Action ID to request on the owner's next update.
    virtual std::string Finish(Character&, const ActionRun&) noexcept { return {}; }
};

struct ActionPolicy
{
    std::set<std::string> channels;
    int priority = 0;
    bool interruptible = true;
    bool resumeOnPop = false;
    bool cancelOnDamage = false;
    float duration = 0; // Optional estimate for the inspector, never a timeout.
};

struct ActionSpec
{
    std::string id, description;
    ActionHandler handler;
    bool playerOnly = false;
    bool requiresInput = false;
    std::string service{};
    bool walkOffset = false;
    ActionPolicy policy{};
    std::function<std::unique_ptr<ActionInstance>()> create{};
    // Side-effect-free preflight, checked before acquiring any channel.
    std::function<bool(const Character&, const ActionRequest&)> canStart{};
    bool catalogOngoing = false;
    bool allowWhileBusy = false;
    bool allowDuringHitStop = false;
    bool Ongoing() const { return bool(create) || catalogOngoing; }
    bool Executable() const { return bool(handler) || bool(create); }
};

class ActionController
{
public:
    std::map<std::string, ActionSpec> actions;
    ActionResult Request(Character& body, const ActionRequest& request, const char*& reason,
                         const std::string& owner, ActionHandle& handle);
    const ActionRun* Find(ActionHandle handle, const std::string& owner) const;
    bool Cancel(Character&, ActionHandle, const std::string& owner);
    void Update(Character& body, float dt);
    void Stop(Character& body, const char* reason);
    void Leave(Character&, const std::string& owner, bool suspend, const char* reason);
    void Resume(const std::string& owner);
    void Damaged(Character&, bool lethal);
    struct Execution
    {
        ActionRun run;
        std::unique_ptr<ActionInstance> instance;
    };
    void Flush(struct BehaviorContext& context);
    const auto& Active() const { return active; }
    const auto& History() const { return history; }
private:
    std::map<ActionHandle, Execution> active;
    std::deque<ActionRun> history;
    void End(Character&, ActionHandle, ActionStatus, const char*);
    bool dispatching = false;
    bool damagePending = false, deathPending = false;
    void ResolveDamage(Character&);
    std::vector<std::pair<std::string, std::string>> deferred;
};

struct ActionReceipt
{
    ActionResult result;
    ActionHandle handle;
};

struct BehaviorContext
{
    Character& body;
    TargetHandle target;
    ActionController& controller;
    std::string owner;
    std::function<void(const std::string&, ActionResult, const char*)> onResult{};
    float elapsed = 0;
    std::vector<std::string> allowed;
    character::BehaviorArgs parameters;
    Vector3 home = Vector3::Zero;
    float dt = 0;
    character::BehaviorArgs traits;
    TargetHandle leader;
    character::StateTuning tuning{};
    float Elapsed() const { return elapsed; }
    float Param(const std::string& key) const { return parameters.at(key); }
    ActionResult Request(const std::string& id, const InputState* input = nullptr, WalkOffset offset = {}) const
    {
        return Start(id, input, offset).result;
    }
    ActionRun Inspect(ActionHandle handle) const
    {
        auto run = controller.Find(handle, owner);
        return run ? *run : ActionRun{0, {}, {}, ActionStatus::Unknown};
    }
    bool Cancel(ActionHandle handle) const { return controller.Cancel(body, handle, owner); }
    ActionReceipt Start(const std::string& id, const InputState* input = nullptr, WalkOffset offset = {}) const
    {
        ActionHandle handle = 0;
        const char* reason = "undeclared Action";
        auto result = std::ranges::find(allowed, id) == allowed.end() ? ActionResult::Unavailable :
                      controller.Request(body, {id, input, target.Resolve(), home, dt, offset, leader.Resolve(), &tuning}, reason, owner, handle);
        if (onResult) onResult(id, result, reason);
        return {result, handle};
    }
};

class Behavior : public IBehavior
{
public:
    virtual std::vector<std::string> InspectSelf() const { return {}; }
    virtual void CaptureConsole(toy::kit::LuaLog*) {}
    virtual std::string Diagnostic() const { return {}; }
    virtual void Lifecycle(BehaviorContext&, Phase) {}
    virtual void Input(BehaviorContext&, const InputState&) {}
    virtual void Tick(BehaviorContext&, float) {}
};

std::unique_ptr<Behavior> MakeLuaStateBehavior(const std::filesystem::path& file, std::string label,
                                               std::optional<std::string> source = {});

struct StateGraph
{
    struct TransitionRule
    {
        std::string from, to, condition;
        Operation operation = Operation::Change;
    };
    std::string id, initial;
    std::vector<character::StateDefinition> states;
    std::vector<TransitionRule> transitions;
    character::AgentSettings agent{};
};

StateGraph ReadDefinition(const std::filesystem::path& file);
std::string DefinitionJson(const StateGraph& definition);
void WriteDefinition(const std::filesystem::path& directory, const StateGraph& definition, bool overwrite);

class CharacterDefinitions;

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

        struct Issue { std::string key, message; };
        character::BehaviorArgs Resolve(const character::BehaviorArgs& overrides) const;
        std::optional<Issue> ParameterIssue(const character::BehaviorArgs& overrides) const;
    };
    std::function<void(const std::string&, ActionResult, const char*)> onResult{};
    std::map<std::string, ActionHandler> services;
    void RegisterAction(ActionSpec spec);
    template<class T>
    void RegisterBehavior(const std::string& id, std::vector<std::string> required)
    {
        BehaviorSpec spec{std::move(required), [](const auto&) { return std::make_unique<T>(); }};
        if (id.empty() || !behaviors.emplace(id, std::move(spec)).second)
            throw std::invalid_argument("Invalid or duplicate Behavior " + id);
    }
    // Bind per-body services only when instantiating the graph. Catalogs stay inert.
    struct Resident
    {
        std::any state;
        std::function<void(float)> update;
    };
    using Bind = std::function<Resident(CharacterRegistry&, Application*, Character&, const character::CharacterData&)>;
    std::vector<Bind> binders;
    bool standardInstalled = false;
    using Module = void (*)(CharacterRegistry&);
    static bool Link(const std::string& game, void (*load)());
    static void AddModule(const std::string& game, Module module);
    static CharacterRegistry ForProject(const std::filesystem::path& game, const character::CharacterData& data,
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
    void LoadScripts(const std::filesystem::path& root);
    std::unique_ptr<Behavior> Create(const character::StateDefinition& row, const std::string& actor) const;
    void Standard(const character::CharacterData& data);
    void CombatActions(const character::CharacterData& data);
    // Empty when the graph needs no implementation from an unlinked game.
    using ActionUsers = std::map<std::string, std::vector<std::string>>;
    ActionUsers CollectActionUsers(const StateGraph& definition) const;
    std::string UnlinkedDependency(const StateGraph& definition) const;
    static const std::map<std::string, BehaviorSpec>& StandardSchemas();
    const BehaviorSpec& StateParameters(const character::StateDefinition& row) const;
    character::BehaviorArgs ResolveParameters(const character::StateDefinition& row) const;
    character::CompanionDesc CompanionDistances(const StateGraph& definition) const;
    void Validate(const character::CharacterData& data, const StateGraph& definition) const;
    std::map<std::string, BehaviorSpec> behaviors;
    std::map<std::string, Condition> conditions;
    std::map<std::string, ActionSpec> actions;
};

// One snapshot per scene. Refresh invalidates definitions for future spawns only.
// Never cache native handlers, actor bindings, Lua VMs or mutable editor drafts.
class CharacterDefinitions
{
public:
    void Clear() { scripts.clear(); verified.clear(); graphs.clear(); }
    const StateGraph& Graph(const std::filesystem::path& file);

private:
    friend struct CharacterRegistry;
    struct Declaration
    {
        CharacterRegistry::BehaviorSpec spec;
        bool inherits = false;
    };
    using Scripts = std::map<std::string, Declaration>;
    static Scripts ReadScripts(const std::filesystem::path& root);
    std::map<std::filesystem::path, Scripts> scripts;
    std::set<std::filesystem::path> verified;
    std::map<std::filesystem::path, StateGraph> graphs;
};

class CharacterRuntime final : public TypedAgent<Character>
{
public:
    CharacterRuntime(Application* app, const character::CharacterData& data, const AgentPlacement& placement,
                     Prefab* target, CharacterRegistry registry, const StateGraph* draft = nullptr,
                     character::EnemyTargeting targeting = character::EnemyTargeting::Fixed);
    ~CharacterRuntime() override { Stop(); }
    void Update(float dt) override { Advance(dt, true); }
    void Advance(float dt, bool runAgent);
    void ProcessInput(const InputState&) override;
    void Stop() override;
    const ActionController& Actions() const { return controller; }
    Character& GetBody() override { return body; }
    const Character& GetBody() const override { return body; }
    Behavior* GetBehavior() override;
    const Behavior* GetBehavior() const override;
    void ReloadScripts(const CharacterRegistry& registry, const StateGraph& definition);
    void SetDialogue(bool playing);
    void SetLeader(Prefab* leader) { context.leader = leader ? leader->GetTargetHandle() : TargetHandle{}; }
    void SetTarget(Prefab* target) { context.target = target ? target->GetTargetHandle() : TargetHandle{}; }
    void Request(Transition t) { pending = std::move(t); }
    const std::string& Reason() const { return reason; }
    // 型が一致する個体固有の状態だけを読み取り専用で公開する。
    template<class T>
    std::shared_ptr<const T> ResidentState() const
    {
        for (const auto& resident : residents)
            if (auto state = std::any_cast<std::shared_ptr<T>>(&resident.state)) return *state;
        return {};
    }
    float AttackRange() const { return context.tuning.combat.attackRange; }
    const CharacterStateMachine& Machine() const { return machine; }
private:
    const char* exitReason = "Exit";
    std::string actorId;
    character::AgentSettings settings;
    struct Binding
    {
        std::vector<std::string> actions;
        character::BehaviorArgs args;
        std::string schema{};
    };
    std::map<std::string, Binding> bindings;
    void Select(const std::string& id);
    Character body;
    std::vector<CharacterRegistry::Resident> residents;
    void UpdateResidents(float dt);
    void ConfigureCombat(const character::CharacterData& data, character::EnemyTargeting targeting,
                         Prefab* player, character::CompanionDesc distances);
    std::function<void(float)> sense;
    bool attacked = false;
    bool dialogue = false;
    ActionController controller;
    BehaviorContext context;
    RuleBasedAgent agent;
    std::map<std::string, std::unique_ptr<Behavior>> behaviors;
    CharacterStateMachine machine;
    std::optional<Transition> pending;
    std::string reason = "Initial";
};
} // namespace toy::kit::runtime
