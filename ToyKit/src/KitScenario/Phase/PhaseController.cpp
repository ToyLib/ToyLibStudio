#include "KitScenario/Phase/PhaseHistory.h"
#include <algorithm>
#include <limits>

namespace toy::kit {

bool ProgressCondition::Matches(int actual) const
{
    switch (comparison)
    {
    case Comparison::Equal: return actual == value;
    case Comparison::NotEqual: return actual != value;
    case Comparison::AtLeast: return actual >= value;
    case Comparison::AtMost: return actual <= value;
    case Comparison::Set: return actual != 0;
    case Comparison::Unset: return actual == 0;
    }
    return false;
}

std::optional<int> PhaseController::ConditionValue(const ProgressCondition& condition) const
{
    if (condition.IsObjective())
    {
        return mObjectives.at(condition.key).Complete() ? 1 : 0;
    }
    return ProgressValue(condition.key);
}

PhaseSnapshot PhaseController::Inspect() const
{
    PhaseSnapshot result{mCurrent, mProgress, mObjectives, {}};
    if (const auto* phase = State())
    {
        for (const auto& route : phase->transitions)
        {
            PhaseRouteState row{route, mCounts.at(result.routes.size()), MeetsConditions(route), {}};
            for (const auto& condition : route.conditions)
            {
                row.actual.push_back(ConditionValue(condition));
            }
            result.routes.push_back(std::move(row));
        }
    }
    return result;
}

bool PhaseController::MeetsConditions(const PhaseTransition& route) const
{
    for (const auto& condition : route.conditions)
    {
        const auto actual = ConditionValue(condition);
        const bool matches = actual && condition.Matches(*actual);
        if (matches == route.matchAny)
        {
            return matches;
        }
    }
    return !route.matchAny;
}

std::optional<int> PhaseController::ProgressValue(const std::string& key) const
{
    const auto it = mProgress.find(key);
    return it == mProgress.end() ? std::nullopt : std::optional<int>{it->second};
}

void PhaseController::ApplyUpdates(const Event& event)
{
    for (const auto& [key, rules] : mUpdates)
    {
        for (const auto& rule : rules)
        {
            if (!rule.when.Matches(event))
            {
                continue;
            }
            auto& current = mProgress[key];
            if (rule.operation == ProgressUpdate::Operation::Set)
            {
                current = rule.value;
            }
            else
            {
                const auto sum = static_cast<std::int64_t>(current) + rule.value;
                current = static_cast<int>(std::clamp<std::int64_t>(sum,
                    std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
            }
            // 同じキーに複数の条件が一致しても、先頭の規則だけを適用する。
            break;
        }
    }
}

void PhaseController::Start(PhaseDesc desc, std::string entry, ProgressUpdateRules updates)
{
    desc.Validate();
    mUpdates = std::move(updates);
    mGroups.clear();
    mDesc = std::move(desc);
    // 選択後のファイル変更で指定先が消えていたら通常の開始位置を使う。
    Transition(mDesc.phases.contains(entry) ? entry : mDesc.initial);
}

void PhaseController::Transition(std::string next)
{
    const auto previous = std::exchange(mCurrent, std::move(next));
    mCounts.assign(State()->transitions.size(), 0);
    mObjectives.clear();
    std::erase_if(mGroups, [this](const auto& item)
    {
        const auto state = State()->Spawner(item.first);
        return state != SpawnerState::Once && state != SpawnerState::Paused;
    });
    for (const auto& route : State()->transitions)
    {
        if (!route.objective.empty())
        {
            mObjectives[route.objective].required = route.spawner.empty() ? route.when.count : 0;
        }
    }
    RefreshGroups();
    mPendingScenario.reset();
    for (const auto& item : State()->events)
    {
        if (!item.startDelay)
        {
            continue;
        }
        mPendingScenario = item.scenario;
        mRemaining = *item.startDelay;
        break;
    }
    if (onTransition)
    {
        onTransition(previous, mCurrent);
    }
}

std::optional<std::string> PhaseController::AdvanceScenario(float dt)
{
    if (!mPendingScenario)
    {
        return std::nullopt;
    }
    mRemaining -= dt;
    if (mRemaining > 0.f)
    {
        return std::nullopt;
    }
    return std::exchange(mPendingScenario, std::nullopt);
}

void PhaseController::RegisterSpawn(const std::string& group, std::uint64_t instance, int slots)
{
    if (!State() || State()->Spawner(group) != SpawnerState::Once || !instance || slots <= 0)
    {
        return;
    }
    auto& run = mGroups[group];
    if (run.registered.insert(instance).second)
    {
        run.slots = slots;
        run.living.insert(instance);
        RefreshGroups();
    }
}

void PhaseController::ReportDespawn(std::uint64_t instance)
{
    for (auto& [id, run] : mGroups)
    {
        if (run.living.erase(instance))
        {
            ++run.lost;
            RefreshGroups();
            break;
        }
    }
}

void PhaseController::RefreshGroups()
{
    // Once が継続する間は、遷移先の条件で過去の撃破も評価する。
    for (const auto& route : State()->transitions)
    {
        if (route.spawner.empty())
        {
            continue;
        }
        const auto& run = mGroups[route.spawner];
        auto& goal = mObjectives.at(route.objective);
        goal.required = run.slots;
        goal.spawned = static_cast<int>(run.registered.size());
        goal.lost = run.lost;
        goal.current = 0;
        for (const auto& event : run.deaths)
        {
            if (route.when.Matches(event))
            {
                ++goal.current;
            }
            else
            {
                ++goal.lost;
            }
        }
    }
}

void PhaseController::UpdateObjectives(float dt)
{
    for (auto& [id, goal] : mObjectives)
    {
        if (!goal.required || goal.lost || (goal.spawned && goal.spawned < goal.required))
        {
            goal.missingSeconds += dt;
        }
        else
        {
            goal.missingSeconds = 0.f;
        }
    }
}

std::string PhaseController::MissingGroup(float graceSeconds) const
{
    if (State())
    {
        for (const auto& route : State()->transitions)
        {
            if (route.spawner.empty())
            {
                continue;
            }
            const auto& goal = mObjectives.at(route.objective);
            if ((!goal.required || goal.spawned < goal.required || goal.lost) && goal.missingSeconds >= graceSeconds)
            {
                return route.spawner;
            }
        }
    }
    return {};
}

bool PhaseController::HandleEvent(const Event& event, bool samePhase, PhaseDecision* decision)
{
    if (decision)
    {
        *decision = {};
        decision->before = mProgress;
    }
    if (!State() || !ReachesPhaseTransitions(event.scope))
    {
        if (decision)
        {
            decision->status = State() ? PhaseDecision::Status::OutsideScope : PhaseDecision::Status::NoPhase;
            decision->state = Inspect();
        }
        return false;
    }
    if (event.name == "Character.Died")
    {
        for (auto& [id, run] : mGroups)
        {
            if (run.living.erase(event.source.instanceId))
            {
                run.deaths.push_back(event);
                RefreshGroups();
                break;
            }
        }
    }
    // 前フェーズで発行済みの死亡通知は継続する個体にだけ反映し、新しい遷移条件には渡さない。
    if (!samePhase)
    {
        if (decision)
        {
            decision->status = PhaseDecision::Status::PreviousPhase;
            decision->state = Inspect();
        }
        return false;
    }
    // 受け取ったイベント自身の遷移条件にも更新後の値を使う。
    ApplyUpdates(event);
    const auto& routes = State()->transitions;
    bool all = !mObjectives.empty();
    for (const auto& route : routes)
    {
        if (route.objective.empty())
        {
            continue;
        }
        auto& progress = mObjectives.at(route.objective);
        if (route.spawner.empty() && !progress.Complete() && route.when.Matches(event))
        {
            ++progress.current;
        }
        all = all && progress.Complete();
    }
    for (size_t i = 0; i < routes.size(); ++i)
    {
        if (routes[i].objective.empty()
            ? MeetsConditions(routes[i]) && routes[i].when.Advance(event, mCounts[i])
            : all)
        {
            if (decision)
            {
                decision->selected = i;
                decision->state = Inspect();
                if (routes[i].objective.empty())
                {
                    // Advance は成立時にカウントをゼロに戻す。
                    decision->state.routes[i].hits = routes[i].when.count;
                }
            }
            Transition(routes[i].next);
            return true;
        }
    }
    if (decision)
    {
        decision->state = Inspect();
    }
    return false;
}

} // namespace toy::kit
