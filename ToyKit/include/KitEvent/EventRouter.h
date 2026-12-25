#pragma once
#include "KitEvent/Signal.h"
#include "KitEvent/Event.h"
#include <stdexcept>
#include <cstdint>
#include <map>
#include <string>
#include <utility>

namespace toy::kit {

namespace runtime { class CharacterRuntime; }

// シーンごとに一つ。Signal 自体は従来通り同期的に Slot を呼ぶ。
class EventRouter
{
public:
    Signal<Event>& On(const std::string& name) { return slots[name]; }
    void Post(Event event)
    {
        if (event.scope == EventScope::Game || event.scope == EventScope::Phase)
            throw std::invalid_argument("Unsupported character event scope");
        pending.push_back(std::move(event));
    }

private:
    friend class runtime::CharacterRuntime;
    // Agent の受信処理は次の判定用に名前を記録するだけで、ここでは遷移しない。
    using Receiver = std::function<void(const std::string&)>;
    void Attach(uint64_t id, Receiver receive) { receivers.insert_or_assign(id, std::move(receive)); }
    void Detach(uint64_t id) { receivers.erase(id); }

public:
    EventRouter() = default;
    EventRouter(const EventRouter&) = delete;
    EventRouter& operator=(const EventRouter&) = delete;

    // 同名の通知も個別に届ける。Slot から発行された分は次の更新に残す。
    void Dispatch()
    {
        if (pending.empty())
        {
            return;
        }
        auto batch = std::exchange(pending, {});
        for (const auto& event : batch)
        {
            switch (event.scope)
            {
                case EventScope::Scene:
                    if (auto it = slots.find(event.name); it != slots.end())
                    {
                        it->second.Emit(event);
                    }
                    break;
                case EventScope::Target:
                    if (auto it = receivers.find(event.targetId); it != receivers.end())
                    {
                        it->second(event.name);
                    }
                    break;
                case EventScope::Broadcast:
                    for (const auto& [id, receive] : receivers)
                    {
                        receive(event.name);
                    }
                    break;
                case EventScope::Game:
                case EventScope::Phase:
                case EventScope::Self: break; // BehaviorContext が直接処理する。
            }
        }
    }

private:
    std::map<uint64_t, Receiver> receivers;
    std::map<std::string, Signal<Event>> slots;
    std::vector<Event> pending;
};

} // namespace toy::kit
