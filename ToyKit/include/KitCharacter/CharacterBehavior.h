#pragma once
#include "KitBehavior/Agent.h"
#include "KitSignal/EventRouter.h"
#include "KitCharacter/BehaviorData.h"
#include "KitCharacter/CharacterFactory.h"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <vector>
#include <set>
#include <string_view>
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
        for (const auto& frame : frames)
        {
            ids.push_back(frame.id);
        }
        return ids;
    }
    size_t Depth() const { return frames.size(); }
private:
    struct Frame { std::string id; float elapsed = 0; };
    std::vector<Frame> frames;
    std::set<std::string> states;
    Notify notify;
};

inline constexpr std::string_view EventPrefix = "Event:";
inline bool ValidEvent(std::string_view name)
{
    auto letter = [](char c) { return ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z'); };
    return !name.empty() && letter(name.front()) &&
           std::ranges::all_of(name, [&](char c) {
               return letter(c) || ('0' <= c && c <= '9') || c == '_' || c == '.';
           });
}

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
    float meleeReach = 0.f;
    bool regrouping = false;
    const std::set<std::string>* events = nullptr;
};

using Condition = std::function<bool(const Observation&)>;
struct Rule
{
    std::string from;
    Condition when;
    Transition request;
};

// 現在の状態と観測結果をルールに照らし、次に要求する状態遷移を選ぶ。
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
// Borrowed for the synchronous request, like input and target.
struct LightSwitch
{
    std::string_view name;
    bool enabled;
};

// name は Character のモーション割り当てキー。同期要求中のみ参照し、再生中は番号を保持する。
struct MotionRequest
{
    std::string_view name;
    float blendIn = .1f;
    float blendOut = 0.f;
    bool loop = false;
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
    std::optional<LightSwitch> light{};
    std::optional<MotionRequest> motion{};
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

// アクションの受付と実行を管理し、発行元ごとに実行状況の照会や中断を受け付ける。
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
    // 次の Agent 判定まで、現在の状態で発行された名前だけを保持する。
    std::set<std::string> events;
    std::function<void(std::string_view, EventTarget)> postEvent;
    void Emit(std::string_view name, EventTarget destination = EventTarget::Self)
    {
        if (!ValidEvent(name))
        {
            throw std::invalid_argument("Invalid Behavior event");
        }
        if (destination == EventTarget::Self)
        {
            events.emplace(name);
        }
        else if (postEvent)
        {
            postEvent(name, destination);
        }
    }
    float Elapsed() const { return elapsed; }
    float Param(const std::string& key) const { return parameters.at(key); }
    std::optional<float> Trait(const std::string& key) const;
    std::optional<int> GetInt(const std::string& key) const { return body.GetInt(key); }
    void SetInt(const std::string& key, int value) { body.SetInt(key, value); }

    // 距離は XZ 平面上で測る。対象が不在・非アクティブ・撃破済みなら値を返さない。
    bool HasTarget() const;
    bool CanSee() const;
    std::optional<float> Distance() const;
    std::optional<float> TargetHomeDistance() const;
    float OffsetDistance(float x = 0, float z = 0) const;

    const std::vector<std::string>& Actions() const { return allowed; }
    const ActionSpec* Describe(const std::string& id) const;
    ActionRun Status(ActionHandle handle) const
    {
        auto run = controller.Find(handle, owner);
        return run ? *run : ActionRun{0, {}, {}, ActionStatus::Unknown};
    }
    bool Cancel(ActionHandle handle) const { return controller.Cancel(body, handle, owner); }
    ActionReceipt Request(const std::string& id, MotionRequest motion) const
    {
        return Request(id, nullptr, {}, {}, motion);
    }
    ActionReceipt Request(const std::string& id, const InputState* input = nullptr, WalkOffset offset = {},
                          std::optional<LightSwitch> light = {},
                          std::optional<MotionRequest> motion = {}) const
    {
        ActionHandle handle = 0;
        const char* reason = "undeclared Action";
        auto result = std::ranges::find(allowed, id) == allowed.end() ? ActionResult::Unavailable :
                      controller.Request(body, {id, input, target.Resolve(), home, dt, offset, leader.Resolve(), &tuning, light, motion}, reason, owner, handle);
        if (onResult)
        {
            onResult(id, result, reason);
        }
        return {result, handle};
    }
};

// 状態への入退場、入力、毎フレームの更新を受け取る振る舞いの共通インターフェース。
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
                                               std::optional<std::string> source = {},
                                               const std::filesystem::path& standardRoot = {});

struct StateGraph
{
    bool operator==(const StateGraph&) const = default;
    struct TransitionRule
    {
        bool operator==(const TransitionRule&) const = default;
        std::string from, to, condition;
        Operation operation = Operation::Change;
    };
    std::string id, initial;
    std::vector<character::StateDefinition> states;
    std::vector<TransitionRule> transitions;
    character::AgentSettings agent{};
};

void ValidateStructure(const StateGraph& definition);
StateGraph ParseDefinition(const std::string& json, const std::string& expectedId);
StateGraph ReadDefinition(const std::filesystem::path& file);
std::string BehaviorOverrides(const StateGraph& original, const StateGraph& edited);
StateGraph ApplyOverrides(const StateGraph& original, const std::filesystem::path& file);
std::string DefinitionJson(const StateGraph& definition);
void WriteDefinition(const std::filesystem::path& directory, const StateGraph& definition, const StateGraph* original = nullptr);

} // namespace toy::kit::runtime
