#include "KitPhase/PhaseController.h"

namespace toy::kit {

void PhaseController::Start(PhaseDesc desc, std::string entry)
{
    desc.Validate();
    mDesc = std::move(desc);
    // 選択後のファイル変更で指定先が消えていたら通常の開始位置を使う。
    Transition(mDesc.phases.contains(entry) ? entry : mDesc.initial);
}

void PhaseController::Transition(std::string next)
{
    const auto previous = std::exchange(mCurrent, std::move(next));
    mCounts.assign(State()->transitions.size(), 0);
    mObjectives.clear();
    mLiving.clear();
    for (const auto& route : State()->transitions)
    {
        if (!route.objective.empty())
        {
            mObjectives[route.objective].required = route.spawner.empty() ? route.when.count : 0;
        }
    }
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
    if (!State() || group.empty() || !instance || slots <= 0)
    {
        return;
    }
    for (const auto& route : State()->transitions)
    {
        if (route.spawner == group)
        {
            auto& progress = mObjectives.at(route.objective);
            progress.required = slots;
            if (mLiving[group].insert(instance).second)
            {
                ++progress.spawned;
            }
        }
    }
}

void PhaseController::ReportDespawn(std::uint64_t instance)
{
    if (!State())
    {
        return;
    }
    for (const auto& route : State()->transitions)
    {
        if (!route.spawner.empty() && mLiving[route.spawner].erase(instance))
        {
            ++mObjectives.at(route.objective).lost;
        }
    }
}

bool PhaseController::HandleEvent(const Event& event)
{
    if (!State() || !ReachesPhaseTransitions(event.scope))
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
        if (!progress.Complete() && route.when.Matches(event)
            && (route.spawner.empty() || mLiving[route.spawner].erase(event.source.instanceId)))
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
