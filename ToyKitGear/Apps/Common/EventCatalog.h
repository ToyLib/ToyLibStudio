#pragma once
#include "KitEvent/EventDocument.h"
#include <map>

namespace toy::kit::gear {
enum class EventUse { Signal, Slot, Scenario, Transition };

struct EventReference
{
    std::string name, location;
    EventUse use;
    EventPayload fields;
    bool IsSignal() const { return use == EventUse::Signal || use == EventUse::Scenario; }
    std::string Issue(const EventRegistry& registry) const;
};

// 編集中の定義は、保存するまで他の編集画面に公開しない。
class EventCatalog
{
public:
    void Open(const std::filesystem::path& game);
    void Scan();
    void Save();
    bool Dirty() const { return file.Dirty() && (existed || !file.data.events.empty()); }
    const EventRegistry& Registry() const { return saved; }
    std::vector<EventDesc>& Definitions() { return file.data.events; }
    std::vector<EventReference> references;
    std::vector<std::string> errors;
private:
    std::filesystem::path root;
    EventFile file;
    bool existed = false;
    EventRegistry saved;
};
}
