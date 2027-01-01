#pragma once

#include "KitWorld/Prefab/Prefab.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace toy::kit {

//=============================================================================
// SpawnGroup<TAgent>
//  シーンが生成した Agent を所有する。出現・退場演出は本体の Actor 更新で進む。
//  通知中の自己破棄を避けるため、退場済みの個体はグループの更新開始時に回収する。
//=============================================================================
template<class TAgent>
class SpawnGroup
{
public:
    explicit SpawnGroup(LifecycleDesc desc = {}) : mDesc(desc) {}

    // 生成に成功した個体を渡す。戻り値はグループが個体を回収するまでの借用参照。
    TAgent& Spawn(std::unique_ptr<TAgent> agent)
    {
        auto& result = *agent;
        mAgents.push_back(std::move(agent));
        result.GetBody().Spawn(mDesc);
        return result;
    }

    template<class CanUpdate>
    void Update(float deltaTime, CanUpdate canUpdate)
    {
        std::erase_if(mAgents, [](const auto& a) {
            if (!a->GetBody().CanCollect())
            {
                return false;
            }
            if constexpr (requires { a->Stop(); })
            {
                a->Stop();
            }
            return true;
        });

        // 行動中に追加された Agent は次の更新から参加する。
        const auto count = mAgents.size();
        for (size_t i = 0; i < count; ++i)
        {
            auto& agent = *mAgents[i];
            const auto& body = agent.GetBody();
            if ((body.IsActive() || body.IsExiting()) && canUpdate(body))
            {
                agent.Update(deltaTime);
            }
        }
    }

    // 所有権を移さず、出現・退場演出中を含む個体を列挙する。
    template<class Visitor>
    void VisitBodies(Visitor visit)
    {
        for (auto& agent : mAgents)
        {
            visit(agent->GetBody());
        }
    }

    void StopAll()
    {
        for (auto& agent : mAgents)
        {
            agent->Stop();
        }
    }

    void Update(float deltaTime)
    {
        Update(deltaTime, [](const auto&) { return true; });
    }

private:
    LifecycleDesc mDesc;
    std::vector<std::unique_ptr<TAgent>> mAgents;
};

} // namespace toy::kit
