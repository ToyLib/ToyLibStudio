#include "KitEvent/EventBus.h"
#include "KitEvent/StandardEvents.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {
EventBus::~EventBus()
{
    for (auto& weak : slots)
    {
        if (auto entry = weak.lock())
        {
            entry->active = false;
        }
    }
}

Connection EventBus::Add(Connection::Entry entry)
{
    std::erase_if(slots, [](auto& weak) { return weak.expired(); });
    auto ptr = std::make_shared<Connection::Entry>(std::move(entry));
    slots.emplace_back(ptr);
    return Connection(std::move(ptr));
}

Connection EventBus::ConnectSlot(std::string_view name, Slot slot, EventScope scope)
{
    if (!slot || (scope != EventScope::Game && scope != EventScope::Scene && scope != EventScope::Phase))
    {
        throw std::invalid_argument("Expected a Game, Scene or Phase slot");
    }
    return Add({registry.Get(name).name, scope, 0, std::move(slot)});
}

Connection EventBus::ConnectSceneSlot(std::uint64_t owner, const SceneSlotDesc& desc, Slot slot)
{
    if (!owner || !slot)
    {
        throw std::invalid_argument("Invalid scene slot owner or handler");
    }
    desc.Validate(&registry);
    auto receive = [owner, desc, slot = std::move(slot), hits = 0](const Event& event) mutable {
        if (desc.Accepts(event.source, owner) && desc.when.Advance(event, hits))
        {
            slot(event);
        }
    };
    return Add({desc.when.event, EventScope::Scene, 0, std::move(receive), true, ++lastSubscription});
}

Connection EventBus::ConnectActor(std::uint64_t id, Slot slot)
{
    if (!id || !slot)
    {
        throw std::invalid_argument("Invalid actor slot");
    }
    return Add({{}, EventScope::Self, id, std::move(slot)});
}

void EventBus::EmitSignal(std::string_view name, EventPayload payload, EventSource source,
                          std::source_location location)
{
    EmitSignal(EventEmissionDesc{std::string(name),std::move(payload),{}}, std::move(source), 0, location);
}

void EventBus::EmitSignal(EventEmissionDesc emission, EventSource source, std::uint64_t targetId,
                          std::source_location location)
{
    Enqueue(registry.Make(std::move(emission),std::move(source),targetId), location);
}

void EventBus::EmitSignal(Event event, std::source_location location)
{
    registry.Validate(event);
    Enqueue(std::move(event), location);
}

void EventBus::Enqueue(Event event, std::source_location location)
{
    Pending item{std::move(event), location, scene, phase, {}, lastSubscription, origin};
    const auto& e = item.event;
    // 個体は発行時の接続を記録する。同じ ID で再生成されても転送しない。
    if (e.scope == EventScope::Self || e.scope == EventScope::Target || e.scope == EventScope::Broadcast)
    {
        for (auto& weak : slots)
        {
            auto s = weak.lock();
            if (s && s->actor && (e.scope == EventScope::Broadcast ||
                s->actor == (e.scope == EventScope::Self ? e.source.instanceId : e.targetId)))
            {
                item.actors.push_back(weak);
            }
        }
    }
    pending.push_back(std::move(item));
}

void EventBus::Dispatch()
{
    if (dispatching || pending.empty())
    {
        return;
    }
    dispatching = true;
    struct Guard
    {
        EventBus& bus;
        ~Guard() { bus.dispatching = false; bus.origin.clear(); }
    } guard{*this};
    auto batch = std::exchange(pending, {});
    // 初回 Enter 後に登録されたシーンの Slot も含め、配送中の追加は次回から。
    const auto snapshot = slots;
    for (const auto& item : batch)
    {
        const auto& e = item.event;
        if (e.scope != EventScope::Game && item.scene != scene)
        {
            continue;
        }
        if (e.scope == EventScope::Phase && item.phase != phase)
        {
            continue;
        }
        origin = item.origin;
        const bool named = ReachesPhaseTransitions(e.scope);
        for (const auto& weak : named ? snapshot : item.actors)
        {
            auto s = weak.lock();
            if (!s || !s->active)
            {
                continue;
            }
            if (named && (s->scope != e.scope || s->name != e.name))
            {
                continue;
            }
            // 発行後に生成された個体と、その通知の再発行元には戻さない。
            if (s->subscription)
            {
                if (s->subscription > item.lastSubscription ||
                    std::ranges::find(origin, s->subscription) != origin.end())
                {
                    continue;
                }
                origin.push_back(s->subscription);
            }
            s->slot(e);
            if (s->subscription)
            {
                origin.pop_back();
            }
        }
        if (named && item.scene == scene && progress &&
            (e.scope != EventScope::Phase || item.phase == phase))
        {
            auto handle = progress;
            handle(e, item.phase == phase, item.location);
        }
    }
}

void EventBus::DispatchPhaseExits()
{
    // シーンの Slot を外す前に、未配送の退出通知だけを順に届ける。
    // Game 宛ては EndScene 後に GameFlow が配送する。
    progress = {};
    auto queued = std::exchange(pending, {});
    for (auto& item : queued)
    {
        if (item.event.scope == EventScope::Scene && item.event.name == Events::Phase::Exited)
        {
            pending.push_back(std::move(item));
        }
    }
    Dispatch();
    for (auto& item : pending)
    {
        if (item.event.scope == EventScope::Game)
        {
            queued.push_back(std::move(item));
        }
    }
    pending = std::move(queued);
}

void EventBus::EndPhase()
{
    ++phase;
    std::erase_if(slots, [](auto& weak) {
        auto s = weak.lock();
        if (!s)
        {
            return true;
        }
        if (s->scope != EventScope::Phase)
        {
            return false;
        }
        s->active = false;
        return true;
    });
    std::erase_if(pending, [](auto& p) { return p.event.scope == EventScope::Phase; });
}

void EventBus::EndScene()
{
    progress = {};
    ++scene;
    link = std::make_shared<SceneLink>(this);
    std::erase_if(slots, [](auto& weak) {
        auto s = weak.lock();
        if (!s)
        {
            return true;
        }
        if (s->scope == EventScope::Game)
        {
            return false;
        }
        s->active = false;
        return true;
    });
    std::erase_if(pending, [](auto& p) { return p.event.scope != EventScope::Game; });
}
} // namespace toy::kit
