#pragma once
#include <limits>
#include "KitGameplay/Agent/Agent.h"
#include "KitEvent/EventBus.h"
#include "KitCharacter/Behavior/StateGraph.h"
#include "KitCharacter/CharacterFactory.h"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>
#include <set>
#include <string_view>
#include <stdexcept>

namespace toy::kit { class LuaLog; struct LuaModules; }
namespace toy::kit::runtime {

struct Transition
{
    Operation operation;
    std::string to;
    std::string reason{};
};

enum class Phase { Enter, Suspend, Resume, Exit };

// 状態ごとに生成し、中断中もローカルデータとタイマーの値を保持する。
class CharacterStateMachine
{
public:
    // 確定した Change の Exit だけ遷移先と原因を渡す。
    using Notify = std::function<void(const std::string&, Phase, const Transition*)>;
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
    struct Frame { std::string id; float elapsed{}; };
    std::vector<Frame> frames;
    std::set<std::string> states;
    Notify notify;
};


// 受信順・発行元・payload を次の判断まで保持する。ポーズ中も容量は固定。
class EventInbox
{
public:
    static constexpr size_t Capacity{256};
    void Push(const Event& event);
    bool contains(std::string_view name) const
    {
        return std::ranges::any_of(entries, [&](const auto& e) { return e.name == name; });
    }
    const std::deque<Event>& Entries() const { return entries; }
    void clear() { entries.clear(); }
private:
    std::deque<Event> entries;
};

struct Observation
{
    const Character& body;
    const Prefab* target;
    float elapsed;
    float delay{3.f};
    bool dialogue{};
    bool actionRunning{};
    bool attacked{};
    Vector3 home{};
    float detectionDistance{37.5f}, disengageDistance{37.5f};
    float meleeReach{};
    bool regrouping{};
    const EventInbox* events{};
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
    float x{}, z{}, speed{2};
    float stopDistance{-1}; // 省略時はキャラクターの既定値を使う。
};
// input や target と同様に、同期要求の処理中だけ参照できる。
struct LightSwitch
{
    std::string_view name;
    bool enabled;
};

// name は Character のモーション割り当てキー。同期要求中のみ参照し、再生中は番号を保持する。
struct MotionRequest
{
    std::string_view name;
    float blendIn{.1f};
    float blendOut{};
    bool loop{};
};

// ワールド座標の XZ。座標の指定漏れを原点への移動と区別する。
struct MoveToRequest
{
    float x{std::numeric_limits<float>::quiet_NaN()};
    float z{std::numeric_limits<float>::quiet_NaN()};
    float speed{2.f};
    float stopDistance{.2f};
    float timeout{10.f};
};

// 開始時の正面を基準に x は右、z は前。
struct DodgeRequest
{
    float x{}, z{};
    // 開始時に進路が塞がれている場合だけ使う左右方向。0 は再試行なし。
    float fallbackSide{};
};

struct OrbitRequest
{
    float duration{1.f};
    float speed{2.f};
    float radius{};
    int side{1};
    bool reverse{true};
};

struct WaitRequest
{
    float duration{1.f};
};

struct GuardRequest
{
    // 構えを含む秒数。省略時は明示的な解除まで維持する。
    std::optional<float> duration{};
};

struct ActionRequest
{
    std::string id;
    const InputState* input{};
    const Prefab* target{};
    Vector3 home{};
    float dt{};
    WalkOffset offset{};
    const Prefab* leader{};
    const character::StateTuning* tuning{};
    std::optional<LightSwitch> light{};
    std::optional<MotionRequest> motion{};
    std::optional<MoveToRequest> moveTo{};
    std::optional<DodgeRequest> dodge{};
    GuardRequest guard{};
    WaitRequest wait{};
    OrbitRequest orbit{};
    const character::StateTuning& State() const
    {
        static const character::StateTuning defaults;
        return tuning ? *tuning : defaults;
    }
};
using ActionHandler = std::function<bool(Character&, const ActionRequest&)>;

using ActionHandle = std::int64_t; // 0 は実行中のアクションがないことを示す。
enum class ActionStatus { Unknown, Running, Suspended, Completed, Cancelled, Failed };
const char* StatusName(ActionStatus status);

struct ActionRun
{
    ActionHandle handle{};
    std::string owner, id;
    ActionStatus status{ActionStatus::Running};
    float elapsed{};
    std::string reason;
    std::uint64_t guardedTarget{};
};

// 受理した要求ごとに生成する。input と target の参照は開始処理中だけ有効。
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
    // 通常終了時だけ参照する。省略時は従来のステータス名を使う。
    virtual std::uint64_t GuardedTarget() const noexcept { return 0; }
    virtual const char* EndReason() const noexcept { return nullptr; }
    // 登録済みのアクション ID を返すと、所有者の次回更新時にそのアクションを要求する。
    virtual std::string Finish(Character&, const ActionRun&) noexcept { return {}; }
};

struct ActionPolicy
{
    std::set<std::string> channels;
    int priority{};
    bool interruptible{true};
    bool resumeOnPop{};
    bool cancelOnDamage{};
    float duration{}; // インスペクター表示用の目安。実行時間を制限しない。
};

enum class ActionArgument
{
    None, Input, Offset, Motion, Light, MoveTo, Dodge, Guard, Wait, MoveToTarget, Orbit
};

enum class ActionSource
{
    Native, Standard, Character
};

struct ActionSpec
{
    std::string id, description;
    ActionHandler handler;
    bool playerOnly{};
    bool requiresInput{};
    std::string service{};
    bool walkOffset{};
    ActionPolicy policy{};
    std::function<std::unique_ptr<ActionInstance>()> create{};
    // チャンネルを取得する前に、状態を変えずに実行可否を判定する。
    std::function<bool(const Character&, const ActionRequest&)> canStart{};
    bool catalogOngoing{};
    bool allowWhileBusy{};
    bool allowDuringHitStop{};
    // 要求・実行履歴には id、実装と引数の解決には preset を使う。
    std::string preset{};
    ActionArgument argument{};
    ActionSource source{};
    bool catalogOnly{};
    bool singlePlayback{};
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
    void Damaged(Character&, bool lethal, bool guarded = false);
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
    bool dispatching{};
    bool damagePending{}, deathPending{}, unguardedPending{};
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
    float elapsed{};
    std::vector<std::string> allowed;
    character::BehaviorArgs parameters;
    Vector3 home{};
    float dt{};
    character::BehaviorArgs traits;
    TargetHandle leader;
    character::StateTuning tuning{};
    EventInbox events;
    std::function<void(EventEmissionDesc, std::source_location)> emitSignal;
    character::ActionBindings actionSlots{};
    std::map<std::string, std::string> signalBindings{};
    void EmitSignalSlot(const std::string& slot, std::source_location location = std::source_location::current())
    {
        if (auto it = signalBindings.find(slot); it != signalBindings.end())
        {
            EmitSignal(EventEmissionDesc{it->second, {}, EventScope::Self}, location);
        }
    }
    void EmitSignal(EventEmissionDesc emission, std::source_location location = std::source_location::current())
    {
        if (!EventDesc::ValidName(emission.event))
        {
            throw std::invalid_argument("Invalid Behavior event");
        }
        if (emitSignal)
        {
            emitSignal(std::move(emission), location);
        }
    }
    void EmitSignal(std::string_view name, std::source_location location = std::source_location::current())
    {
        EmitSignal(EventEmissionDesc{std::string(name), {}, {}}, location);
    }
    float Elapsed() const { return elapsed; }
    float Param(const std::string& key) const { return parameters.at(key); }
    std::optional<float> Trait(const std::string& key) const;
    std::optional<int> GetInt(const std::string& key) const { return body.GetInt(key); }
    void SetInt(const std::string& key, int value) { body.SetInt(key, value); }

    // 距離は XZ 平面上で測る。対象が不在・非アクティブ・撃破済みなら値を返さない。
    std::uint64_t TargetId() const { return HasTarget() ? target.InstanceId() : 0; }
    std::uint64_t TargetAttackId() const;
    bool TargetAttacking() const { return TargetAttackId() != 0; }
    bool TargetAttackActive() const;
    bool TargetFacingMe() const;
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
    bool GuardSucceeded(ActionHandle handle) const
    {
        const auto* run = controller.Find(handle, owner);
        return run && run->guardedTarget && run->guardedTarget == TargetId();
    }
    bool Cancel(ActionHandle handle) const { return controller.Cancel(body, handle, owner); }
    bool HasSlot(const std::string& name) const { return actionSlots.contains(name); }
    const std::string& SlotAction(const std::string& name) const
    {
        static const std::string kUnbound;
        const auto it = actionSlots.find(name);
        return it == actionSlots.end() ? kUnbound : it->second;
    }

    ActionReceipt RequestSlot(const std::string& name, MotionRequest motion) const
    {
        return Request(SlotAction(name), motion);
    }

    ActionReceipt RequestSlot(const std::string& name, const InputState* input = nullptr, WalkOffset offset = {},
                              std::optional<LightSwitch> light = {}, std::optional<MotionRequest> motion = {},
                              std::optional<MoveToRequest> moveTo = {}, std::optional<DodgeRequest> dodge = {},
                              GuardRequest guard = {}, WaitRequest wait = {}, OrbitRequest orbit = {}) const
    {
        return Request(SlotAction(name), input, offset, light, motion, moveTo, dodge, guard, wait, orbit);
    }

    ActionReceipt Request(const std::string& id, MotionRequest motion) const
    {
        return Request(id, nullptr, {}, {}, motion);
    }
    ActionReceipt Request(const std::string& id, const InputState* input = nullptr, WalkOffset offset = {},
                          std::optional<LightSwitch> light = {},
                          std::optional<MotionRequest> motion = {},
                          std::optional<MoveToRequest> moveTo = {},
                          std::optional<DodgeRequest> dodge = {}, GuardRequest guard = {}, WaitRequest wait = {}, OrbitRequest orbit = {}) const
    {
        ActionHandle handle = 0;
        const char* reason = "undeclared Action";
        auto result = std::ranges::find(allowed, id) == allowed.end() ? ActionResult::Unavailable :
                      controller.Request(body, {id, input, target.Resolve(), home, dt, offset, leader.Resolve(), &tuning, light, motion, moveTo, dodge, guard, wait, orbit}, reason, owner, handle);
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
                                               std::shared_ptr<const std::string> source,
                                               std::shared_ptr<const LuaModules> modules = {});

} // namespace toy::kit::runtime
