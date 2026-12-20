#pragma once

#include "ToyGen/ToyGen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>

namespace vectorwing {

struct Entity
{
    Vector3 position;
    bool active = false;
};

// 自機、敵、弾の移動と衝突を計算する。乱数の種を固定すると同じ展開を再現できる。
class Flight
{
public:
    static constexpr std::size_t EnemyCount = 12;
    static constexpr std::size_t ShotCount = 24;
    static constexpr int StartingHull = 3;
    static constexpr float ScrollSpeed = 22.0f;
    static constexpr float ShotHitDistance = 1.65f;
    static constexpr float PlayerHitDistance = 2.1f;

    explicit Flight(unsigned seed) : mRandom(seed) { Reset(); }

    void Reset()
    {
        player = {};
        enemies = {};
        shots = {};
        hull = StartingHull;
        hits = 0;
        elapsed = 0.0f;
        mSpawn = 0.15f;
        mCooldown = 0.0f;
        mInvulnerable = 0.0f;
    }

    // 一定時間分の移動と発射、当たり判定を進めて機体の耐久値を更新する。
    void Step(float seconds, float horizontal, float vertical, bool fire)
    {
        if (!(seconds > 0.0f) || hull == 0)
        {
            return;
        }
        const float dt = std::min(seconds, 0.08f);
        elapsed += dt;
        const auto previousPlayer = player;
        const float length = std::max(1.0f, std::hypot(horizontal, vertical));
        player.x = std::clamp(player.x + horizontal / length * 13.0f * dt, -11.0f, 11.0f);
        player.y = std::clamp(player.y + vertical / length * 10.0f * dt, -4.5f, 6.0f);

        mCooldown = std::max(0.0f, mCooldown - dt);
        if (fire && mCooldown == 0.0f)
        {
            if (auto* shot = Available(shots))
            {
                *shot = {player + Vector3{0.0f, 0.0f, 1.7f}, true};
                mCooldown = 0.14f;
            }
        }

        mSpawn -= dt;
        if (mSpawn <= 0.0f)
        {
            if (auto* enemy = Available(enemies))
            {
                std::uniform_real_distribution<float> x(-10.0f, 10.0f);
                std::uniform_real_distribution<float> y(-3.8f, 5.3f);
                *enemy = {Vector3{x(mRandom), y(mRandom), 105.0f}, true};
                mSpawn += std::max(0.38f, 1.0f - 0.012f * elapsed);
            }
        }

        mInvulnerable = std::max(0.0f, mInvulnerable - dt);
        const Vector3 enemyTravel{0.0f, 0.0f, -ScrollSpeed * dt};
        const Vector3 shotTravel{0.0f, 0.0f, 81.0f * dt};
        for (auto& shot : shots)
        {
            if (!shot.active)
            {
                continue;
            }
            const Vector3 next = shot.position + shotTravel;
            Entity* firstHit = nullptr;
            double earliest = std::numeric_limits<double>::infinity();
            for (auto& enemy : enemies)
            {
                if (!enemy.active)
                {
                    continue;
                }
                const auto contact = toygen::SweepSpheres(shot.position, next, 0.0f,
                    enemy.position, enemy.position + enemyTravel, ShotHitDistance);
                if (contact && *contact < earliest)
                {
                    earliest = *contact;
                    firstHit = &enemy;
                }
            }
            if (firstHit)
            {
                firstHit->active = false;
                ++hits;
            }
            shot.position = next;
            shot.active = !firstHit && next.z < 125.0f;
        }
        for (auto& enemy : enemies)
        {
            if (!enemy.active)
            {
                continue;
            }
            const Vector3 next = enemy.position + enemyTravel;
            if (mInvulnerable == 0.0f &&
                toygen::SweepSpheres(previousPlayer, player, 0.0f, enemy.position, next, PlayerHitDistance))
            {
                --hull;
                mInvulnerable = 1.0f;
                enemy.active = false;
            }
            enemy.position = next;
            enemy.active = enemy.active && next.z > -12.0f;
        }
    }

    Vector3 player;
    std::array<Entity, EnemyCount> enemies{};
    std::array<Entity, ShotCount> shots{};
    int hull = StartingHull;
    unsigned hits = 0;
    float elapsed = 0.0f;

private:
    template<std::size_t N>
    static Entity* Available(std::array<Entity, N>& pool)
    {
        const auto slot = std::find_if(pool.begin(), pool.end(), [](const Entity& e) { return !e.active; });
        return slot == pool.end() ? nullptr : &*slot;
    }

    std::mt19937 mRandom;
    float mSpawn = 0.0f;
    float mCooldown = 0.0f;
    float mInvulnerable = 0.0f;
};

} // namespace vectorwing
