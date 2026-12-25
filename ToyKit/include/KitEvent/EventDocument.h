#pragma once
#include "KitEvent/EventRegistry.h"
#include <filesystem>
#include <optional>

namespace toy { class AssetManager; }

namespace toy::kit {
struct FlowDefinition;
struct PhaseDocument;
struct ScenarioDesc;
namespace runtime { struct StateGraph; }

// KitGear/Events.json はゲーム固有の定義だけを保持する。
struct EventDocument
{
    std::vector<EventDesc> events;
    bool operator==(const EventDocument&) const = default;
    void RegisterInto(EventRegistry& registry) const;
    void Validate() const;
};

EventDocument ParseEvents(const std::string& json);
std::string EventsJson(const EventDocument& document);
EventDocument ReadEvents(const std::filesystem::path& file);
void RegisterProjectEvents(EventRegistry& registry, const toy::AssetManager& assets);
EventRegistry ProjectEvents(const std::filesystem::path& game);

class EventFile
{
public:
    EventDocument data;
    void Open(const std::filesystem::path& path);
    bool ChangedOnDisk() const;
    bool Dirty() const { return !source || data != baseline; }
    void Save();
private:
    std::filesystem::path file;
    std::optional<std::string> source;
    EventDocument baseline;
};

enum class EventUse { Signal, Slot, Scenario, Transition, SceneTransition, PhaseTransition };

constexpr bool ScopeMismatch(EventUse use, EventScope scope)
{
    return (use == EventUse::SceneTransition && !ReachesSceneTransitions(scope)) ||
           (use == EventUse::PhaseTransition && !ReachesPhaseTransitions(scope));
}

struct EventReference
{
    std::string name, location;
    EventUse use;
    EventPayload fields;
    int count = 1;
    // 保存済み参照から編集位置を特定する。コード上の参照では空のまま。
    std::string node;
    int routeIndex = -1;
    std::filesystem::path file;
    void Validate(const EventRegistry& registry) const;
    bool IsSignal() const { return use == EventUse::Signal || use == EventUse::Scenario; }
    std::string Issue(const EventRegistry& registry) const;
};

std::vector<EventReference> CollectEventReferences(const FlowDefinition&);
std::vector<EventReference> CollectEventReferences(const PhaseDocument&);
std::vector<EventReference> CollectEventReferences(const ScenarioDesc&);
std::vector<EventReference> CollectEventReferences(const runtime::StateGraph&);

template<class Document>
void ValidateEventReferences(const EventRegistry& registry, const Document& data)
{
    for (const auto& ref : CollectEventReferences(data)) ref.Validate(registry);
}
}
