#pragma once

#include "KitBehavior/ActionDuration.h"
#include "KitBehavior/IAction.h"
#include "KitBehavior/AgentStates.h"
#include "KitCore/KitStateMachine.h"

#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace toy::kit {

//=============================================================================
// CompositeBehavior<State>
//  Agent に渡す前に、状態ごとの行動と遷移条件を登録する。
//  ・行動の更新後に登録順で条件を調べ、最初に成立した遷移を次の更新で適用する。
//  ・行動時間は条件判定に使う値。時間切れで遷移させる場合も条件を登録する。
//=============================================================================
template<class State>
class CompositeBehavior : public IBehavior
{
protected:
    enum class TargetSource { Target, Leader };
    CompositeBehavior(State initial, TargetSource source) : mInitial(initial), mSource(source) {}

public:
    using Condition = std::function<bool(const ActionContext&)>;

    explicit CompositeBehavior(State initial) : CompositeBehavior(initial, TargetSource::Target) {}
    CompositeBehavior(const CompositeBehavior&) = delete;
    CompositeBehavior& operator=(const CompositeBehavior&) = delete;

    // 追跡を解除するときは nullptr を渡す。対象の破棄後も行動側では対象なしとして扱う。
    void SetTarget(Prefab* target) { SetTarget(target ? target->GetTargetHandle() : TargetHandle{}); }
    void SetTarget(TargetHandle target)
    {
        if (auto* ctx = StateContext())
        {
            if (mSource == TargetSource::Leader)
            {
                ctx->SetLeader(std::move(target));
            }
            else
            {
                ctx->SetTarget(std::move(target));
            }
        }
        else
        {
            mTarget = std::move(target);
        }
    }
    TargetHandle GetTarget() const
    {
        const auto* ctx = StateContext();
        if (!ctx)
        {
            return mTarget;
        }
        return mSource == TargetSource::Leader ? ctx->LeaderRef() : ctx->TargetRef();
    }

    State GetState() const { return mFSM.GetState(); }

    // 被弾など、通常の遷移条件より優先する外部イベント用。
    void RequestState(State next)
    {
        assert(mBody && mActions.count(next));
        mFSM.To(next);
    }

    // maxSec が正なら状態に入るたびに抽選し、それ以外は duration を 0 秒にする。
    // 同じ状態を再登録すると行動と時間範囲を置き換える。登録は OnStart の前に済ませる。
    void AddAction(State state, std::unique_ptr<IAction> action, float minSec = 0.0f, float maxSec = 0.0f)
    {
        assert(!mBody && action);
        mActions[state] = {std::move(action), minSec, maxSec};
    }

    // name は一覧の出力に使う条件の短い呼び名。
    void AddTransition(State from, State to, Condition condition, const char* name = "")
    {
        assert(!mBody && condition);
        mTransitions.push_back({from, to, std::move(condition), to, {}, name});
    }

    // 条件が成立した時点で一度だけ抽選する。外れた場合も必ず代替行動へ遷移する。
    void AddChoice(State from, State first, State second, Condition ready,
                   std::function<float(const ActionContext&)> firstChance, const char* name = "")
    {
        assert(!mBody && ready && firstChance);
        mTransitions.push_back({from, first, std::move(ready), second, std::move(firstChance), name});
    }

    // 組み立てた内容を、状態ごと・判定順に1行ずつ返す。構成の確認や比較に使う。
    std::vector<std::string> Describe(const std::function<std::string(State)>& stateName) const
    {
        std::map<State, std::vector<std::string>> byState;
        for (const auto& [state, entry] : mActions)
        {
            byState[state].push_back(stateName(state) + " (" + std::to_string(entry.minSec) + ".." +
                                     std::to_string(entry.maxSec) + "s)");
        }
        for (const auto& rule : mTransitions)
        {
            auto line = "  " + stateName(rule.from) + " -> " + stateName(rule.to);
            if (rule.firstChance)
            {
                line += " | " + stateName(rule.alternative);
            }
            byState[rule.from].push_back(line + " : " + rule.name);
        }
        std::vector<std::string> lines;
        for (const auto& [state, entries] : byState)
        {
            lines.insert(lines.end(), entries.begin(), entries.end());
        }
        return lines;
    }

    void OnStart(Prefab& body) override
    {
        mBody = &body;
        // 配置済みの座標を、徘徊や帰還の基準として記録する。
        mHomePosition = StateContext() ? StateContext()->HomePosition() : body.GetPosition();
        assert(mActions.count(mInitial));
        for (const auto& rule : mTransitions)
        {
            assert(mActions.count(rule.from) && mActions.count(rule.to) && mActions.count(rule.alternative));
        }

        for (const auto& entry : mActions)
        {
            const State state = entry.first;
            IAction* action = entry.second.action.get();
            mFSM.Register(state,
                [this, action](float dt) { action->OnUpdate(Context(), dt); },
                [this, state, action]
                {
                    const auto& settings = mActions.at(state);
                    mDuration = settings.maxSec > 0.0f ? RandomDuration(settings.minSec, settings.maxSec) : 0.0f;
                    action->OnEnter(Context());
                },
                [this, action] { action->OnExit(Context()); });
        }
        mFSM.Start(mInitial);
    }

    void OnExit(AgentContext&) override { mPaused = true; }

    void OnEnter(AgentContext&) override
    {
        if (std::exchange(mPaused, false))
        {
            mActions.at(mFSM.GetState()).action->OnResume(Context());
        }
    }

    void OnUpdate(Prefab&, float deltaTime) override
    {
        mFSM.Update(deltaTime);
        const auto ctx = Context();
        for (const auto& rule : mTransitions)
        {
            if (rule.from == mFSM.GetState() && rule.condition(ctx))
            {
                State next = rule.to;
                if (rule.firstChance)
                {
                    const float chance = rule.firstChance(ctx);
                    if (chance <= 0.0f || (chance < 1.0f && std::rand() / (RAND_MAX + 1.0) >= chance))
                    {
                        next = rule.alternative;
                    }
                }
                mFSM.To(next);
                break;
            }
        }
    }

private:
    struct ActionEntry
    {
        std::unique_ptr<IAction> action;
        float minSec;
        float maxSec;
    };

    struct Transition
    {
        State from;
        State to;
        Condition condition;
        State alternative;
        std::function<float(const ActionContext&)> firstChance;
        std::string name;
    };

    ActionContext Context() const
    {
        auto* target = GetTarget().Resolve();
        if (StateContext() && target && !target->IsActive())
        {
            target = nullptr;
        }
        return {*mBody, target, mFSM.GetTimer(), mDuration, mHomePosition};
    }

    bool mPaused = false;

    State mInitial;
    TargetSource mSource;
    Prefab* mBody { nullptr };
    TargetHandle mTarget;
    Vector3 mHomePosition { Vector3::Zero };
    float mDuration       { 0.0f };
    std::unordered_map<State, ActionEntry> mActions;
    std::vector<Transition> mTransitions;
    KitStateMachine<State> mFSM;
};

} // namespace toy::kit
