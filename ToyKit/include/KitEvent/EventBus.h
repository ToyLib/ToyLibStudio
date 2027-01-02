#pragma once
#include "KitEvent/SceneSlotDesc.h"
#include <functional>
#include <source_location>
#include <memory>
#include <utility>

namespace toy::kit {

using Slot = std::function<void(const Event&)>;

class Connection
{
    friend class EventBus;
    struct Entry
    {
        std::string name;
        EventScope scope;
        std::uint64_t actor;
        Slot slot;
        bool active{true};
        std::uint64_t subscription{}; // 個体の Scene 購読だけに割り当てる。
    };
    std::shared_ptr<Entry> entry;
    explicit Connection(std::shared_ptr<Entry> value) : entry(std::move(value)) {}
public:
    Connection() = default;
    Connection(Connection&&) = default;
    Connection& operator=(Connection&& other) noexcept
    {
        if (this != &other)
        {
            Disconnect();
            entry = std::move(other.entry);
        }
        return *this;
    }
    ~Connection() { Disconnect(); }
    void Disconnect()
    {
        if (entry)
        {
            entry->active = false;
        }
        entry.reset();
    }
    bool Connected() const { return entry && entry->active; }
};

class EventBus
{
public:
    EventBus() = default;
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;
    ~EventBus();
    EventRegistry& Registry() { return registry; }
    const EventRegistry& Registry() const { return registry; }
    [[nodiscard]] Connection ConnectSlot(std::string_view name, Slot slot, EventScope scope = EventScope::Scene);
    [[nodiscard]] Connection ConnectSceneSlot(std::uint64_t owner, const SceneSlotDesc& desc, Slot slot);
    [[nodiscard]] Connection ConnectActor(std::uint64_t instanceId, Slot slot);
    void EmitSignal(Event event, std::source_location location = std::source_location::current());
    void EmitSignal(EventEmissionDesc emission, EventSource source = {}, std::uint64_t targetId = 0,
                    std::source_location location = std::source_location::current());
    void EmitSignal(std::string_view name, EventPayload payload = {}, EventSource source = {},
                    std::source_location location = std::source_location::current());
    void Dispatch();
    void EndPhase();
    void EndScene();

private:
    friend class EventTriggerComponent;
    friend class IScene;
    // 同じシーン内ならフェーズ切替後も GameFlow の判定を続ける。
    std::function<void(const Event&, bool samePhase, std::source_location)> progress;
    void DispatchPhaseExits();
    void Enqueue(Event event, std::source_location location);
    // Actor の破棄がシーン終了より遅れても、次のシーンへ発行させない。
    struct SceneLink { EventBus* bus; };
    std::shared_ptr<SceneLink> link{std::make_shared<SceneLink>(this)};
    using Recipient = std::weak_ptr<Connection::Entry>;
    struct Pending
    {
        Event event;
        std::source_location location{};
        std::uint64_t scene, phase;
        std::vector<Recipient> actors;
        std::uint64_t lastSubscription;
        std::vector<std::uint64_t> origin;
    };
    Connection Add(Connection::Entry entry);
    EventRegistry registry;
    std::vector<Recipient> slots;
    std::vector<Pending> pending;
    std::uint64_t scene{}, phase{};
    std::uint64_t lastSubscription{};
    std::vector<std::uint64_t> origin;
    bool dispatching{};
};

} // namespace toy::kit
