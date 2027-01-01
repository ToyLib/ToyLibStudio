#pragma once

#include "KitGameplay/Spawn/SpawnGroup.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace toy::kit {

// 出現地点ごとに maxAlive 個の生成枠を確保し、各枠で再出現までの時間を管理する。
struct SpawnPointDesc
{
    bool operator==(const SpawnPointDesc&) const = default;
    Vector3 position;
    size_t maxAlive{1};
    float radius{3.0f}; // 複数体の場合は中心からこの距離の円周上に等間隔で配置
    std::optional<float> respawnDelaySec; // 未指定なら種類ごとの待ち時間を使う
    bool onTop{};
};

struct SpawnerDesc
{
    bool operator==(const SpawnerDesc&) const = default;
    std::string type;
    float respawnDelaySec{10.f};
    std::vector<SpawnPointDesc> points;
    std::string id;
    std::optional<size_t> sampleCount{};
};

struct DropPoolDesc
{
    bool operator==(const DropPoolDesc&) const = default;
    std::string id;
    std::string object;
    std::vector<std::string> groups;
    size_t count{1};
};

struct SpawnChoice
{
    bool operator==(const SpawnChoice&) const = default;
    size_t group{};
    size_t point{};
    std::string pool;
};

void ValidateDropPhases(const PhaseDesc& phases, const std::vector<DropPoolDesc>& pools,
                        const std::map<std::string, InteractionSpec>& interactions);
void ValidateDropPools(const std::vector<SpawnerDesc>& groups, const std::vector<DropPoolDesc>& pools);
std::vector<SpawnChoice> PlanSpawns(const std::vector<SpawnerDesc>& groups,
                                    const std::vector<DropPoolDesc>& pools, unsigned seed);

struct DropProgress
{
    size_t remaining{};
    size_t available{};
};

// 1種類の生成方法を複数地点で共有する。個体の所有と回収は SpawnGroup が担当。
template<class TAgent>
class Spawner
{
public:
    using Factory = std::function<std::unique_ptr<TAgent>(const Vector3&)>;

    Spawner(float respawnDelaySec, Factory factory)
        : mRespawnDelaySec(respawnDelaySec), mFactory(std::move(factory)) {}

    // ここでは位置と生成枠だけを登録する。初回の生成は次の Update で行う。
    void AddPoint(const SpawnPointDesc& desc)
    {
        // 生成枠ごとに待ち時間を持つ。ほかの個体が倒れてもタイマーはリセットしない。
        auto& point = mPoints.emplace_back();
        point.delay = desc.respawnDelaySec.value_or(mRespawnDelaySec);
        for (size_t i = 0; i < desc.maxAlive; ++i)
        {
            Vector3 pos = desc.position;
            if (desc.maxAlive > 1)
            {
                const float angle = Math::TwoPi * static_cast<float>(i) / desc.maxAlive;
                pos.x += desc.radius * std::cos(angle);
                pos.z += desc.radius * std::sin(angle);
            }
            point.slots.push_back({pos});
        }
    }

    void SetState(SpawnerState state, const std::function<void(Prefab&)>& requestExit = {})
    {
        if (state == mState)
        {
            return;
        }
        mState = state;
        if (state != SpawnerState::Inactive && state != SpawnerState::ExitStage)
        {
            return;
        }
        for (auto& point : mPoints)
        {
            for (auto& slot : point.slots)
            {
                if (state == SpawnerState::ExitStage)
                {
                    if (auto* body = slot.body.Resolve(); body && requestExit)
                    {
                        requestExit(*body);
                    }
                    continue;
                }
                if (auto* body = slot.body.Resolve())
                {
                    body->Despawn();
                }
                // 前の個体の退場通知は新しい生成枠に届かない。
                slot = Slot{slot.position};
            }
        }
    }

    // 待ち時間は OnDespawned から数える。生成関数が nullptr を返した枠は次の更新で再試行する。
    void Update(float deltaTime, SpawnGroup<TAgent>& group)
    {
        if (mState != SpawnerState::Active && mState != SpawnerState::Once)
        {
            return;
        }
        for (auto& point : mPoints)
        {
            for (auto& slot : point.slots)
            {
                if (mState == SpawnerState::Once && slot.spawned)
                {
                    continue;
                }
                // 初回は待ち時間ゼロ。退場演出が完了するまで同じ枠には生成しない。
                auto& remaining = *slot.timer;
                if (!remaining)
                {
                    continue;
                }
                *remaining -= deltaTime;
                if (*remaining > 0.0f)
                {
                    continue;
                }

                auto agent = mFactory(slot.position);
                if (!agent)
                {
                    continue;
                }
                remaining.reset();
                slot.spawned = true;
                slot.body = agent->GetBody().GetTargetHandle();
                // 地点の追加で vector が再配置されても Signal から安全に通知できる。
                agent->GetBody().OnDespawned().Connect(
                    [timer = slot.timer, delay = point.delay](const LifecycleEvent&)
                    {
                        *timer = delay;
                    });
                group.Spawn(std::move(agent));
            }
        }
    }

private:
    struct Slot
    {
        Vector3 position;
        TargetHandle body{};
        bool spawned{};
        // 値なしは個体が生存中、正の値は再出現待ち、0 は生成可能。
        // 消滅通知からも書き込むため、枠の移動に影響されない場所に保持する。
        std::shared_ptr<std::optional<float>> timer{std::make_shared<std::optional<float>>(0.0f)};
    };
    struct Point
    {
        float delay;
        std::vector<Slot> slots;
    };

    SpawnerState mState{SpawnerState::Active};
    float mRespawnDelaySec;
    Factory mFactory;
    std::vector<Point> mPoints;
};

} // namespace toy::kit
