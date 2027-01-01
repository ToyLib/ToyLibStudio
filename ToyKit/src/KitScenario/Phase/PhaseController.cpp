#include "KitScenario/Phase/PhaseController.h"

namespace toy::kit {

void PhaseController::Start(PhaseDesc desc, std::string entry)
{
    desc.Validate();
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

bool PhaseController::HandleEvent(const Event& event, bool samePhase)
{
    if (!State() || !ReachesPhaseTransitions(event.scope))
    {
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
        return false;
    }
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
        if (routes[i].objective.empty() ? routes[i].when.Advance(event, mCounts[i]) : all)
        {
            Transition(routes[i].next);
            return true;
        }
    }
    return false;
}

} // namespace toy::kit
