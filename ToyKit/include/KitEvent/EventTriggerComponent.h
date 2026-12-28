#pragma once

#include "Engine/Core/Component.h"
#include "KitEvent/EventBus.h"
#include <algorithm>
#include <string>
#include <utility>

namespace toy::kit {

// 発火条件は呼び出し側が判定する。シーン遷移や演出は購読側に任せる。
class EventTriggerComponent final : public toy::Component
{
public:
    struct Desc
    {
        Event event;
        bool enabled{true};
        bool once{};
        float cooldown{}; // 秒
    };

    EventTriggerComponent(toy::Actor* owner, EventBus& bus, Desc desc)
        : Component(owner), mBus(bus.link), mDesc(std::move(desc)) {}

    void SetEnabled(bool enabled) { mDesc.enabled = enabled; }

    // 有効・無効の設定を維持したまま再発火を許可する。
    void Reset()
    {
        mFired = false;
        mRemaining = 0.0f;
    }

    bool CanFire() const { return !mBus.expired() && mDesc.enabled && !(mDesc.once && mFired) && mRemaining <= 0.0f; }

    bool Fire()
    {
        if (!CanFire())
        {
            return false;
        }

        auto bus = mBus.lock();
        if (!bus)
        {
            return false;
        }
        bus->bus->EmitSignal(mDesc.event);
        mFired = true;
        mRemaining = mDesc.cooldown;
        return true;
    }

    void OnUpdate(float deltaTime) override
    {
        if (mRemaining > 0.0f)
        {
            mRemaining = std::max(0.0f, mRemaining - deltaTime);
        }
    }

private:
    std::weak_ptr<EventBus::SceneLink> mBus;
    Desc mDesc;
    float mRemaining{};
    bool mFired{};
};

} // namespace toy::kit
