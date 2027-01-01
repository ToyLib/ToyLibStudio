#pragma once

#include "KitGameplay/MovementUtil.h"
#include <optional>
#include <set>
#include <span>
#include <string>

namespace toy::kit
{
struct QuestObjective
{
    const char* id{};
    const char* prompt{};
    const char* hint{};
    float radius{3.f};
    bool finishesQuest{};
};

// 調査の確定は会話や演出の正常終了時に行う。近くにいるだけでは進行しない。
class QuestProgress
{
public:
    bool Complete(const std::string& id)
    {
        return !id.empty() && mDone.insert(id).second;
    }

    bool Done(const std::string& id) const { return mDone.contains(id); }
    const std::set<std::string>& Completed() const { return mDone; }
    void Clear() { mDone.clear(); }

    std::optional<std::size_t> Next(std::span<const QuestObjective> goals) const
    {
        std::optional<std::size_t> first;
        for (std::size_t i = 0; i < goals.size(); ++i)
        {
            if (Done(goals[i].id))
            {
                if (goals[i].finishesQuest)
                {
                    return std::nullopt;
                }
            }
            else if (!first)
            {
                first = i;
            }
        }
        return first;
    }

    // 同時に範囲に入った場合は定義順を優先する。未配置の目標は選択しない。
    template<class Locate>
    std::optional<std::size_t> Nearby(std::span<const QuestObjective> goals, const Vector3& player, Locate locate) const
    {
        if (!Next(goals))
        {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < goals.size(); ++i)
        {
            const auto& goal = goals[i];
            if (!Done(goal.id))
            {
                const std::optional<Vector3> position = locate(goal.id);
                if (position && NearXZ(player, *position, goal.radius))
                {
                    return i;
                }
            }
        }
        return std::nullopt;
    }

private:
    std::set<std::string> mDone;
};
}
