#pragma once

#include "KitBehavior/IBehavior.h"
#include "KitPrefab/Prefab.h"
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace toy::kit {

class AgentStates;

// 各状態が共有する個体情報。条件には読み取り専用で渡す。
class AgentContext
{
public:
    Prefab& Body() { return mBody; }
    const Prefab& Body() const { return mBody; }
    const Vector3& HomePosition() const { return mHome; }
    void SetTarget(TargetHandle target) { mTarget = std::move(target); }
    TargetHandle TargetRef() const { return mTarget; }
    // 追従先と戦闘の標的は寿命が異なる。
    void SetLeader(TargetHandle leader) { mLeader = std::move(leader); }
    TargetHandle LeaderRef() const { return mLeader; }
    void SetBeforeUpdate(std::function<void(AgentContext&, float)> fn) { mBeforeUpdate = std::move(fn); }
    const Prefab* Target() const;
    std::string_view State() const;
    float Elapsed() const;
    bool HasStates() const;
    bool InDialogue() const { return mDialogue; }
    bool RequestState(std::string_view id);

    // 状態をまたぐ個体処理。最初の登録だけを受け付け、Stop で解放する。
    void SetResidentUpdate(std::function<void(float)> update);

    template<class Event, class Fn>
    void Listen(Signal<Event>& signal, Fn handler)
    {
        mListeners.push_back(signal.Subscribe([this, fn = std::move(handler)](const Event& event) {
            if (mBody.IsActive())
            {
                fn(event);
            }
        }));
    }

    AgentContext(const AgentContext&) = delete;

private:
    friend class AgentStates;
    AgentContext(Prefab& body, AgentStates& states) : mBody(body), mStates(states) {}
    bool mDialogue = false;
    Prefab& mBody;
    AgentStates& mStates;
    Vector3 mHome = Vector3::Zero;
    TargetHandle mTarget, mLeader;
    std::function<void(AgentContext&, float)> mBeforeUpdate;
    std::function<void(float)> mResidentUpdate;
    std::vector<std::shared_ptr<void>> mListeners;
};

// 所有権ごと Agent に渡す。一つの定義から複数個体を作る factory は上位層に置く。
class AgentStateBuilder
{
public:
    using Condition = std::function<bool(const AgentContext&)>;
    explicit AgentStateBuilder(std::string initial) : mInitial(std::move(initial)) {}
    void SetTarget(TargetHandle target) { mTarget = std::move(target); }
    // 個体の初期化は初期状態の入場前に一度だけ行う。
    void SetInitializer(std::function<void(AgentContext&)> init) { mInit = std::move(init); }
    void AddState(std::string id, std::unique_ptr<IBehavior> behavior);
    void AddTransition(std::string from, std::string to, Condition when, std::string reason);
    void AddGlobalTransition(std::string to, Condition when, std::string reason);
    void AddRequiredTransition(std::string to, Condition when, std::string reason);

private:
    friend class AgentStates;
    enum class Priority { Required, Global, Local };
    struct State { std::string id; std::unique_ptr<IBehavior> behavior; bool started = false; };
    struct Rule { Priority priority; std::string from, to; Condition when; std::string reason; };
    std::function<void(AgentContext&)> mInit;
    std::string mInitial;
    TargetHandle mTarget;
    std::vector<State> mStates;
    std::vector<Rule> mRules;
};

struct AgentTransition
{
    std::string from, to, reason;
    float elapsed;
};

// Body より先に破棄する。単一 Behavior の場合は FSM を確保しない。
class AgentStates
{
public:
    AgentStates(Prefab& body, std::unique_ptr<IBehavior> single);
    AgentStates(Prefab& body, AgentStateBuilder builder);
    ~AgentStates();
    AgentStates(const AgentStates&) = delete;
    AgentContext& Context() { return mContext; }
    const AgentContext& Context() const { return mContext; }
    std::string_view Current() const;
    std::string_view Pending() const;
    std::string_view TransitionError() const;
    float Elapsed() const;
    const std::deque<AgentTransition>& History() const;
    bool RequestState(std::string_view id);
    bool ForceState(std::string_view id);
    void SetDialogue(bool playing);
    // 死亡など、通常の更新を待てない必須遷移を確定する。行動や時間は進めない。
    void ApplyRequired();
    bool HasStates() const { return bool(mMachine); }
    bool IsStopped() const { return mStopped; }
    IBehavior* Behavior() const;
    // プレビュー用。取得しても未入場の状態を開始しない。
    IBehavior* FindBehavior(std::string_view id) const;

private:
    template<class> friend class Agent;
    struct Machine;
    void Start();
    void Update(float dt);
    void Input(const InputState& input);
    void Collision(const CollisionEvent& event);
    void Stop();
    void Enter(IBehavior& behavior, bool first);
    void Exit(IBehavior& behavior);
    bool Ready();
    bool Queue(std::string_view id, bool force);
    AgentContext mContext;
    std::unique_ptr<IBehavior> mSingle;
    std::unique_ptr<Machine> mMachine;
    float mElapsed = 0;
    bool mStarted = false;
    bool mStopped = false;
    bool mSwitching = false;
    bool mUpdating = false;
};

} // namespace toy::kit
