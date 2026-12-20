#pragma once

#include "Engine/Core/Component.h"
#include "KitSignal/Signal.h"
#include <algorithm>
#include <string>
#include <utility>

namespace toy::kit {

// 通知中だけ参照する。後で使う場合は ID をコピーする。
struct EventTriggeredEvent
{
    const std::string& eventID;
    toy::Actor* source;
};

// 発火条件は呼び出し側が判定する。シーン遷移や演出は購読側に任せる。
class EventTriggerComponent final : public toy::Component
{
public:
    struct Desc
    {
        std::string eventID;
        bool enabled = true;
        bool once = false;
        float cooldown = 0.0f; // 秒
    };

    EventTriggerComponent(toy::Actor* owner, Desc desc)
        : Component(owner), mDesc(std::move(desc)) {}

    Signal<EventTriggeredEvent>& OnTriggered() { return mTriggered; }
    void SetEnabled(bool enabled) { mDesc.enabled = enabled; }

    // 有効・無効の設定を維持したまま再発火を許可する。
    void Reset()
    {
        mFired = false;
        mRemaining = 0.0f;
    }

    bool CanFire() const { return mDesc.enabled && !(mDesc.once && mFired) && mRemaining <= 0.0f; }

    bool Fire()
    {
        if (!CanFire())
        {
            return false;
        }

        mFired = true;
        mRemaining = mDesc.cooldown;
        mTriggered.Emit({mDesc.eventID, GetOwner()});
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
    Desc mDesc;
    Signal<EventTriggeredEvent> mTriggered;
    float mRemaining = 0.0f;
    bool mFired = false;
};

} // namespace toy::kit
