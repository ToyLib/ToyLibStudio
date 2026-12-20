#include "KitBehavior/AgentStates.h"
#include "KitCore/KitStateMachine.h"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace toy::kit {

const Prefab* AgentContext::Target() const
{
    auto* body = mTarget.Resolve();
    return body && body->IsActive() ? body : nullptr;
}

std::string_view AgentContext::State() const { return mStates.Current(); }
bool AgentContext::HasStates() const { return mStates.HasStates(); }
float AgentContext::Elapsed() const { return mStates.Elapsed(); }
bool AgentContext::RequestState(std::string_view id) { return mStates.RequestState(id); }

void AgentContext::SetResidentUpdate(std::function<void(float)> update)
{
    if (!update || mResidentUpdate || mStates.IsStopped())
    {
        throw std::logic_error("Invalid or duplicate Agent resident update");
    }
    mResidentUpdate = std::move(update);
}

void AgentStateBuilder::AddState(std::string id, std::unique_ptr<IBehavior> behavior)
{
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    if (!behavior || id.empty() || letters.find(id.front()) == letters.npos ||
        id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != id.npos ||
        std::ranges::any_of(mStates, [&](const auto& s) { return s.id == id; }))
    {
        throw std::invalid_argument("Invalid or duplicate Agent state: " + id);
    }
    mStates.push_back({std::move(id), std::move(behavior)});
}

void AgentStateBuilder::AddTransition(std::string from, std::string to, Condition when, std::string reason)
{
    mRules.push_back({Priority::Local, std::move(from), std::move(to), std::move(when), std::move(reason)});
}

void AgentStateBuilder::AddGlobalTransition(std::string to, Condition when, std::string reason)
{
    mRules.push_back({Priority::Global, {}, std::move(to), std::move(when), std::move(reason)});
}

void AgentStateBuilder::AddRequiredTransition(std::string to, Condition when, std::string reason)
{
    mRules.push_back({Priority::Required, {}, std::move(to), std::move(when), std::move(reason)});
}

struct AgentStates::Machine
{
    using Priority = AgentStateBuilder::Priority;
    struct Rule
    {
        Priority priority;
        size_t from, to;
        AgentStateBuilder::Condition when;
        std::string reason;
    };

    std::function<void(AgentContext&)> init;
    std::optional<size_t> resume;
    std::vector<AgentStateBuilder::State> states;
    std::vector<Rule> rules;
    KitStateMachine<size_t> fsm;
    size_t initial;
    std::optional<size_t> forced, requested;
    const Rule* pending = nullptr; // rules は構築後に変更しない
    std::deque<AgentTransition> history;
    std::string error;

    Machine(AgentStates& owner, AgentStateBuilder builder) : init(std::move(builder.mInit)), states(std::move(builder.mStates))
    {
        owner.mContext.SetTarget(std::move(builder.mTarget));
        std::unordered_map<std::string, size_t> ids;
        for (size_t i = 0; i < states.size(); ++i)
        {
            ids.emplace(states[i].id, i);
        }
        auto resolve = [&](const std::string& id) {
            auto it = ids.find(id);
            if (it == ids.end())
            {
                throw std::invalid_argument("Unknown Agent state: " + id);
            }
            return it->second;
        };
        initial = resolve(builder.mInitial);
        for (auto& rule : builder.mRules)
        {
            const auto from = rule.priority == Priority::Local ? resolve(rule.from) : states.size();
            const auto to = resolve(rule.to);
            if (from == to || !rule.when)
            {
                throw std::invalid_argument("Invalid transition: " + rule.reason);
            }
            rules.push_back({rule.priority, from, to, std::move(rule.when), std::move(rule.reason)});
        }
        for (size_t i = 0; i < states.size(); ++i)
        {
            auto& state = states[i];
            fsm.Register(
                i,
                [&owner, &state](float dt) {
                    if (!owner.mStopped && owner.mContext.Body().IsActive())
                    {
                        state.behavior->OnUpdate(owner.mContext.Body(), dt);
                    }
                },
                [&owner, &state] {
                    owner.Enter(*state.behavior, !std::exchange(state.started, true));
                },
                [&owner, &state] {
                    owner.Exit(*state.behavior);
                });
        }
    }

    const Rule* Match(Priority priority, const AgentContext& ctx) const
    {
        for (const auto& rule : rules)
        {
            if (rule.priority == priority && (priority == Priority::Required || rule.to != fsm.GetState()) &&
                (priority != Priority::Local || rule.from == fsm.GetState()) && rule.when(ctx))
            {
                return &rule;
            }
        }
        return nullptr;
    }

    // 会話開始・終了時はポーズ中でも入退場だけを確定し、時間や行動は進めない。
    void Update(AgentStates& owner, float dt, bool dialogueChanged = false, bool requiredOnly = false)
    {
        const auto& ctx = owner.mContext;
        const auto* required = Match(Priority::Required, ctx);
        if (requiredOnly && !required)
        {
            return;
        }
        // 先に取り出し、入退場・更新からの要求は次回まで残す。
        const auto force = std::exchange(forced, {});
        const auto request = std::exchange(requested, {});
        const auto* candidate = std::exchange(pending, nullptr);
        const auto current = fsm.GetState();
        auto reserve = [&](size_t to, const std::string& reason) {
            auto failure = states[to].behavior->PrepareEnter();
            if (!failure.empty())
            {
                error = states[to].id + ": " + failure;
                return;
            }
            error.clear();
            if (history.size() == 64)
            {
                history.pop_front();
            }
            history.push_back({states[current].id, states[to].id, reason, fsm.GetTimer()});
            fsm.To(to);
        };
        if (required)
        {
            if (required->to != current)
            {
                if (dialogueChanged && ctx.InDialogue())
                {
                    resume = current;
                }
                reserve(required->to, required->reason);
            }
        }
        else if (dialogueChanged)
        {
            if (!ctx.InDialogue() && resume && *resume != current)
            {
                reserve(*resume, "Resume");
            }
        }
        else if (force)
        {
            reserve(*force, "Force");
        }
        else if (candidate && candidate->priority == Priority::Global && candidate->when(ctx))
        {
            reserve(candidate->to, candidate->reason);
        }
        else if (request)
        {
            reserve(*request, "Request");
        }
        else if (candidate && candidate->priority == Priority::Local && candidate->when(ctx))
        {
            reserve(candidate->to, candidate->reason);
        }

        if (dialogueChanged || requiredOnly)
        {
            if (!ctx.InDialogue())
            {
                resume.reset();
            }
            fsm.ApplyPending();
            return;
        }
        fsm.Update(dt);
        if (owner.mStopped || !ctx.Body().IsActive())
        {
            return;
        }
        pending = Match(Priority::Global, ctx);
        if (!pending)
        {
            pending = Match(Priority::Local, ctx);
        }
    }
};

AgentStates::AgentStates(Prefab& body, std::unique_ptr<IBehavior> single)
    : mContext(body, *this), mSingle(std::move(single)) {}

AgentStates::AgentStates(Prefab& body, AgentStateBuilder builder)
    : mContext(body, *this), mMachine(std::make_unique<Machine>(*this, std::move(builder))) {}

AgentStates::~AgentStates()
{
    // デストラクタからユーザーコードは呼ばない。
    mContext.mListeners.clear();
}

void AgentStates::Start()
{
    mContext.mHome = mContext.Body().GetPosition();
    if (mMachine)
    {
        for (auto& state : mMachine->states)
        {
            state.behavior->mStateContext = &mContext;
        }
    }
    Ready();
}

bool AgentStates::Ready()
{
    if (mStopped || mSwitching || !mContext.Body().IsActive())
    {
        return false;
    }
    if (!mStarted)
    {
        mStarted = true;
        if (mMachine)
        {
            if (mMachine->init)
            {
                mMachine->init(mContext);
            }
            mMachine->fsm.Start(mMachine->initial);
        }
        else if (mSingle)
        {
            Enter(*mSingle, true);
        }
    }
    return !mStopped && mContext.Body().IsActive() && Behavior();
}

void AgentStates::Enter(IBehavior& behavior, bool first)
{
    if (mStopped)
    {
        return;
    }
    // 退場中に同じ遷移先が再予約されても、再入場や履歴の重複を起こさない。
    if (mMachine)
    {
        if (mMachine->requested == mMachine->fsm.GetState())
        {
            mMachine->requested.reset();
        }
        if (mMachine->forced == mMachine->fsm.GetState())
        {
            mMachine->forced.reset();
        }
    }
    mSwitching = true;
    if (first)
    {
        behavior.OnStart(mContext.Body());
    }
    if (!mStopped)
    {
        behavior.OnEnter(mContext);
    }
    mSwitching = false;
}

void AgentStates::Exit(IBehavior& behavior)
{
    mSwitching = true;
    behavior.OnExit(mContext);
    mContext.mListeners.clear();
    mSwitching = false;
}

void AgentStates::Stop()
{
    if (mStopped)
    {
        return;
    }
    mStopped = true;
    if (mStarted && !mSwitching && Behavior())
    {
        Exit(*Behavior());
    }
    mContext.mListeners.clear();
    if (!mUpdating)
    {
        mContext.mResidentUpdate = {};
    }
}

void AgentStates::Update(float dt)
{
    if (mUpdating || !Ready())
    {
        return;
    }
    mUpdating = true;
    if (mContext.mBeforeUpdate)
    {
        mContext.mBeforeUpdate(mContext, dt);
    }
    if (mMachine)
    {
        mMachine->Update(*this, dt);
    }
    else
    {
        mElapsed += dt;
        mSingle->OnUpdate(mContext.Body(), dt);
    }
    if (!mStopped && mContext.Body().IsActive() && mContext.mResidentUpdate)
    {
        mContext.mResidentUpdate(dt);
    }
    if (mStopped)
    {
        mContext.mResidentUpdate = {};
    }
    mUpdating = false;
}

void AgentStates::ApplyRequired()
{
    if (!mMachine || mUpdating || !Ready())
    {
        return;
    }
    mUpdating = true;
    mMachine->Update(*this, 0, false, true);
    mUpdating = false;
}

void AgentStates::SetDialogue(bool playing)
{
    if (!mMachine || mUpdating || mContext.mDialogue == playing || !Ready())
    {
        return;
    }
    mContext.mDialogue = playing;
    mUpdating = true;
    mMachine->Update(*this, 0, true);
    mUpdating = false;
    if (mStopped)
    {
        mContext.mResidentUpdate = {};
    }
}

void AgentStates::Input(const InputState& input)
{
    if (!Ready() || mContext.InDialogue())
    {
        return;
    }
    // 死亡などの必須遷移が成立していれば、前の状態で技を発動させない。
    if (mMachine && mMachine->Match(Machine::Priority::Required, mContext))
    {
        return;
    }
    Behavior()->OnInput(mContext.Body(), input);
}

void AgentStates::Collision(const CollisionEvent& event)
{
    if (Ready())
    {
        Behavior()->OnCollision(mContext.Body(), event);
    }
}

IBehavior* AgentStates::Behavior() const
{
    if (!mMachine)
    {
        return mSingle.get();
    }
    return mMachine->states[mStarted ? mMachine->fsm.GetState() : mMachine->initial].behavior.get();
}

IBehavior* AgentStates::FindBehavior(std::string_view id) const
{
    if (!mMachine)
    {
        return id == Current() ? mSingle.get() : nullptr;
    }
    for (const auto& state : mMachine->states)
    {
        if (state.id == id)
        {
            return state.behavior.get();
        }
    }
    return nullptr;
}

std::string_view AgentStates::Current() const
{
    if (!mMachine)
    {
        return "Default";
    }
    return mMachine->states[mStarted ? mMachine->fsm.GetState() : mMachine->initial].id;
}

float AgentStates::Elapsed() const { return mMachine ? mMachine->fsm.GetTimer() : mElapsed; }

const std::deque<AgentTransition>& AgentStates::History() const
{
    static const std::deque<AgentTransition> empty;
    return mMachine ? mMachine->history : empty;
}

bool AgentStates::Queue(std::string_view id, bool force)
{
    if (!mMachine || mStopped || Current() == id)
    {
        return false;
    }
    for (size_t i = 0; i < mMachine->states.size(); ++i)
    {
        if (mMachine->states[i].id == id)
        {
            (force ? mMachine->forced : mMachine->requested) = i;
            return true;
        }
    }
    return false;
}

bool AgentStates::RequestState(std::string_view id) { return Queue(id, false); }
bool AgentStates::ForceState(std::string_view id) { return Queue(id, true); }

std::string_view AgentStates::TransitionError() const
{
    return mMachine ? std::string_view(mMachine->error) : std::string_view{};
}

std::string_view AgentStates::Pending() const
{
    if (!mMachine || mStopped)
    {
        return {};
    }
    const auto& m = *mMachine;
    if (m.forced)
    {
        return m.states[*m.forced].id;
    }
    if (m.pending && m.pending->priority == Machine::Priority::Global)
    {
        return m.states[m.pending->to].id;
    }
    if (m.requested)
    {
        return m.states[*m.requested].id;
    }
    if (m.pending)
    {
        return m.states[m.pending->to].id;
    }
    return {};
}

} // namespace toy::kit
