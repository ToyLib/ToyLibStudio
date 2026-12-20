#pragma once
#include "KitSignal/Signal.h"
#include <map>
#include <string>
#include <utility>

namespace toy::kit {

enum class EventTarget { Self, Scene };

// 配送までに発行元が消えてもよいように、発行時の情報だけをコピーする。
struct BehaviorEvent
{
    std::string name;
    std::string sender; // キャラクター定義 ID。同じ種類の個体では共通。
    std::string state;
};

// シーンごとに一つ。Signal 自体は従来通り同期的に Slot を呼ぶ。
class EventRouter
{
public:
    Signal<BehaviorEvent>& On(const std::string& name) { return slots[name]; }
    void Post(BehaviorEvent event) { pending.push_back(std::move(event)); }

    // 同名の通知も個別に届ける。Slot から発行された分は次の更新に残す。
    void Dispatch()
    {
        if (pending.empty()) return;
        auto batch = std::exchange(pending, {});
        for (const auto& event : batch)
            if (auto it = slots.find(event.name); it != slots.end())
                it->second.Emit(event);
    }

private:
    std::map<std::string, Signal<BehaviorEvent>> slots;
    std::vector<BehaviorEvent> pending;
};

} // namespace toy::kit
