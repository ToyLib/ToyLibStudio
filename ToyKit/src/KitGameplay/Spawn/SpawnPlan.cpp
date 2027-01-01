#include "KitGameplay/Spawn/Spawner.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>

namespace toy::kit
{

void ValidateDropPhases(const PhaseDesc& phases, const std::vector<DropPoolDesc>& pools,
                        const std::map<std::string, InteractionSpec>& interactions)
{
    for (const auto& pool : pools)
    {
        auto spec = interactions.find(pool.object);
        if (spec == interactions.end() || !spec->second.IsCollect())
        {
            throw std::invalid_argument("Drop requires Collect: " + pool.object);
        }
        std::string active;
        for (const auto& [name, phase] : phases.phases)
        {
            for (const auto& group : pool.groups)
            {
                if (phase.Spawner(group) == SpawnerState::Inactive)
                {
                    continue;
                }
                if (phase.Spawner(group) != SpawnerState::Once || (!active.empty() && active != name))
                {
                    throw std::invalid_argument("Drop groups require one Once phase: " + group);
                }
                active = name;
            }
        }
        if (active.empty() || std::ranges::any_of(pool.groups, [&](const auto& group)
            { return phases.phases.at(active).Spawner(group) != SpawnerState::Once; }) ||
            !phases.phases.at(active).InteractionEnabled(pool.object, spec->second, pool.object))
        {
            throw std::invalid_argument("Inactive drop group or interaction: " + pool.id);
        }
    }
    for (const auto& [name, phase] : phases.phases)
    {
        for (const auto& route : phase.transitions)
        {
            const auto& filter = route.when.filter;
            if (route.when.event != "Item.Collected" || !filter.contains("dropId"))
            {
                continue;
            }
            const auto& id = std::get<std::string>(filter.at("dropId"));
            auto pool = std::ranges::find(pools, id, &DropPoolDesc::id);
            if (pool == pools.end() || phase.Spawner(pool->groups.front()) != SpawnerState::Once ||
                route.when.count > static_cast<int>(pool->count) || (filter.contains("itemId") &&
                std::get<std::string>(filter.at("itemId")) != interactions.at(pool->object).itemId))
            {
                throw std::invalid_argument("Unreachable drop objective: " + id);
            }
        }
    }
}

void ValidateDropPools(const std::vector<SpawnerDesc>& groups, const std::vector<DropPoolDesc>& pools)
{
    std::set<std::string> used, ids;
    for (const auto& group : groups)
    {
        if (group.sampleCount && (!*group.sampleCount || *group.sampleCount > group.points.size() ||
            group.id.empty() || std::ranges::any_of(group.points, [](const auto& p) { return p.maxAlive != 1; })))
        {
            throw std::invalid_argument("Invalid sampleCount or maxAlive: " + group.id);
        }
    }
    for (const auto& pool : pools)
    {
        if (!DefinitionPaths::ValidId(pool.id) || !ids.insert(pool.id).second ||
            !pool.object.starts_with("Object/") || !DefinitionPaths::ValidId(pool.object.substr(7)))
        {
            throw std::invalid_argument("Invalid drop pool or object: " + pool.id);
        }
        size_t total{};
        for (const auto& id : pool.groups)
        {
            const auto group = std::ranges::find(groups, id, &SpawnerDesc::id);
            if (group == groups.end() || !group->sampleCount || !used.insert(id).second)
            {
                throw std::invalid_argument("Missing, unsampled or repeated drop group: " + id);
            }
            total += *group->sampleCount;
        }
        if (!pool.count || pool.count > total)
        {
            throw std::invalid_argument("Invalid guaranteed drop count: " + pool.id);
        }
    }
}

std::vector<SpawnChoice> PlanSpawns(const std::vector<SpawnerDesc>& groups,
                                    const std::vector<DropPoolDesc>& pools, unsigned seed)
{
    ValidateDropPools(groups, pools);
    std::mt19937 random(seed);
    std::vector<SpawnChoice> result;
    for (size_t i = 0; i < groups.size(); ++i)
    {
        const auto& group = groups[i];
        std::vector<size_t> indices(group.points.size());
        std::iota(indices.begin(), indices.end(), size_t{});
        if (group.sampleCount)
        {
            std::shuffle(indices.begin(), indices.end(), random);
            indices.resize(*group.sampleCount);
            std::ranges::sort(indices);
        }
        for (auto point : indices)
        {
            result.push_back({i, point, {}});
        }
    }
    // 種類ごとの当選数を固定せず、採用済みの全地点から重複なしで選ぶ。
    for (const auto& pool : pools)
    {
        std::vector<size_t> candidates;
        for (size_t i = 0; i < result.size(); ++i)
        {
            if (std::ranges::find(pool.groups, groups[result[i].group].id) != pool.groups.end())
            {
                candidates.push_back(i);
            }
        }
        std::shuffle(candidates.begin(), candidates.end(), random);
        for (size_t i = 0; i < pool.count; ++i)
        {
            result[candidates[i]].pool = pool.id;
        }
    }
    return result;
}

} // namespace toy::kit
