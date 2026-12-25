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
    bool Dirty() const { return !source || data != baseline; }
    void Save();
private:
    std::filesystem::path file;
    std::optional<std::string> source;
    EventDocument baseline;
};

void ValidateEventReferences(const EventRegistry&, const FlowDefinition&);
void ValidateEventReferences(const EventRegistry&, const PhaseDocument&);
void ValidateEventReferences(const EventRegistry&, const ScenarioDesc&);
void ValidateEventReferences(const EventRegistry&, const runtime::StateGraph&);
}
