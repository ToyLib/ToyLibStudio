#pragma once

#include "KitCharacter/Combat/Health.h"
#include "KitEvent/Event.h"
#include <cmath>
#include <functional>
#include <stdexcept>
#include <utility>

namespace toy::kit
{
// 生成と退場はシーンが担当し、ここでは現在の一体だけを追跡する。
class BossEncounter
{
public:
    void Track(Character& boss)
    {
        mBody = boss.GetTargetHandle();
        mInstanceId = mBody.InstanceId();
        mDefinitionId = boss.DefinitionId();
        mMissingTime = 0.f;
    }

    Character* Resolve() const { return dynamic_cast<Character*>(mBody.Resolve()); }

    bool Matches(const EventSource& source) const
    {
        // 退場後の通知にも対応するため、個体 ID を生成時に値で保存する。
        return mInstanceId != 0 && source.instanceId == mInstanceId && source.definitionId == mDefinitionId;
    }

    bool HasLeft() const
    {
        const auto* boss = Resolve();
        return !boss || boss->IsDespawned();
    }

    bool MissingFor(float dt, float timeout)
    {
        if (Resolve())
        {
            mMissingTime = 0.f;
            return false;
        }
        if (std::isfinite(dt) && dt > 0.f)
        {
            mMissingTime += dt;
        }
        return mMissingTime >= timeout;
    }

    void Reset() { *this = BossEncounter{}; }

private:
    TargetHandle mBody;
    std::uint64_t mInstanceId{};
    std::string mDefinitionId;
    float mMissingTime{};
};

// 一撃で閾値を越えても生存させ、初到達時だけ形態変更などを通知する。
// この個体の標準ダメージ下限は遷移後も維持する。継続戦闘時は SetMinimumHP で解除する。
inline void StopAtHealth(Character& boss, int floor, std::function<void(Character&)> reached)
{
    const auto status = boss.GetStatus();
    if (!status || floor <= 0 || floor >= status->hp || !reached)
    {
        throw std::invalid_argument("Invalid boss health threshold");
    }
    boss.OnDamaged().Connect([&boss, floor, reached = std::move(reached)](const DamageEvent& hit) mutable
    {
        if (hit.remainingHp == floor && reached)
        {
            auto notify = std::exchange(reached, {});
            notify(boss);
        }
    });
    health::SetMinimumHP(boss, floor);
}
}
