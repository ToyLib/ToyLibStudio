#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitEvent/EventRegistry.h"
#include <filesystem>
#include <optional>

namespace toy::kit {
struct CharacterDesc;
struct ObjectDesc;
struct FlowDefinition;
struct FlowDocument;
struct PhaseDesc;
struct ScenarioDesc;
namespace runtime { struct StateGraph; }

// 定義データ/Events.json はゲーム固有の定義だけを保持する。
struct ProgressKeyDesc
{
    std::string key;
    std::string label;
    std::vector<ProgressUpdate> updates{};
    bool operator==(const ProgressKeyDesc&) const = default;
};

struct EventDocument
{
    std::vector<EventDesc> events;
    std::vector<ProgressKeyDesc> progressKeys{};
    bool operator==(const EventDocument&) const = default;
    EventRegistry Build(EventRegistry base = {}) const;
    void Validate() const;
};

EventDocument ParseEvents(const std::string& json);
std::string EventsJson(const EventDocument& document);
EventDocument ReadEvents(const std::filesystem::path& file);
void RegisterProjectEvents(EventRegistry& registry, const DefinitionPaths& paths);
EventRegistry ProjectEvents(const DefinitionPaths& paths);

class EventFile
{
public:
    EventDocument data;
    void Open(const std::filesystem::path& path);
    bool ChangedOnDisk() const;
    bool Dirty() const { return !source || data != baseline; }
    void Save(const DefinitionPaths& paths);
private:
    std::filesystem::path file;
    std::optional<std::string> source;
    EventDocument baseline;
};

enum class EventUse { Signal, Slot, SceneSlot, Scenario, SceneTransition, PhaseTransition };

constexpr bool ScopeMismatch(EventUse use, EventScope scope)
{
    return (use == EventUse::SceneSlot && scope != EventScope::Scene) ||
           (use == EventUse::SceneTransition && !ReachesSceneTransitions(scope)) ||
           (use == EventUse::PhaseTransition && !ReachesPhaseTransitions(scope));
}

// 定義内の論理位置。ファイルや表示形式には依存しない。
struct EventReferenceLocation
{
    std::string ownerID;  // シーン、フェーズ、台本のノード、または状態
    std::string targetID;
    int routeIndex{-1};
    std::string scenarioID;
    bool operator==(const EventReferenceLocation&) const = default;
};

struct EventReference
{
    std::string name;
    EventUse use;
    EventPayload fields;
    int count{1};
    EventReferenceLocation location;
    std::optional<EventScope> scope;
    bool operator==(const EventReference&) const = default;
    void Validate(const EventRegistry& registry) const;
    bool IsSignal() const { return use == EventUse::Signal || use == EventUse::Scenario; }
    std::string Issue(const EventRegistry& registry) const;
};

std::vector<EventReference> CollectEventReferences(const CharacterDesc&);
std::vector<EventReference> CollectEventReferences(const ObjectDesc&);
std::vector<EventReference> CollectEventReferences(const FlowDefinition&);
std::vector<EventReference> CollectEventReferences(const FlowDocument&);
std::vector<EventReference> CollectEventReferences(const PhaseDesc&);
std::vector<EventReference> CollectEventReferences(const ScenarioDesc&);
std::vector<EventReference> CollectEventReferences(const runtime::StateGraph&);

template<class Document>
bool MatchesReference(const EventReference& saved, const Document& current)
{
    for (const auto& ref : CollectEventReferences(current))
    {
        if (ref == saved)
        {
            return true;
        }
    }
    return false;
}

template<class Document>
void ValidateEventReferences(const EventRegistry& registry, const Document& data)
{
    for (const auto& ref : CollectEventReferences(data))
    {
        ref.Validate(registry);
    }
}
}
