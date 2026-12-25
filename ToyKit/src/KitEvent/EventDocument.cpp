#include "KitEvent/EventDocument.h"
#include "KitStudio/JsonDocument.h"
#include "KitStudio/GearPaths.h"
#include "../JsonKeys.h"
#include <array>
#include <fstream>
#include <stdexcept>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
constexpr std::array scopes{"Game", "Scene", "Phase", "Self", "Target", "Broadcast"};
constexpr std::array types{"Boolean", "Integer", "Number", "String"};

template<class Enum>
Enum ParseEnum(const std::string& value, const auto& names)
{
    auto it = std::ranges::find(names, value);
    if (it == names.end()) throw std::invalid_argument("Unknown event scope or type: " + value);
    return static_cast<Enum>(it - names.begin());
}

std::string ReadText(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}
}

void EventDocument::RegisterInto(EventRegistry& registry) const
{
    auto next = registry;
    for (const auto& event : events) next.Register(event);
    registry = std::move(next);
}

void EventDocument::Validate() const
{
    EventRegistry registry;
    for (const auto& event : events) registry.Register(event);
}

EventDocument ParseEvents(const std::string& json)
{
    const auto root = Json::parse(json);
    detail::CheckKeys(root, {"events"});
    EventDocument document;
    for (const auto& item : root.at("events").get_ref<const Json::array_t&>())
    {
        detail::CheckKeys(item, {"name","description","scope","fields"});
        EventDesc event{item.at("name").get<std::string>(), item.value("description", ""),
                        ParseEnum<EventScope>(item.value("scope","Scene"), scopes)};
        if (item.contains("fields"))
        {
            for (const auto& field : item.at("fields").get_ref<const Json::array_t&>())
            {
                detail::CheckKeys(field, {"name","type","required","choices"});
                event.fields.push_back({field.at("name").get<std::string>(),
                    ParseEnum<EventFieldType>(field.at("type").get<std::string>(), types),
                    field.value("required", true), field.value("choices", std::vector<std::string>{})});
            }
        }
        document.events.push_back(std::move(event));
    }
    document.Validate();
    return document;
}

std::string EventsJson(const EventDocument& document)
{
    document.Validate();
    Json events = Json::array();
    for (const auto& event : document.events)
    {
        Json item{{"name", event.name}};
        if (!event.description.empty()) item["description"] = event.description;
        if (event.defaultScope != EventScope::Scene) item["scope"] = scopes.at(static_cast<size_t>(event.defaultScope));
        for (const auto& field : event.fields)
        {
            Json value{{"name", field.name}, {"type", types.at(static_cast<size_t>(field.type))}};
            if (!field.required) value["required"] = false;
            if (!field.choices.empty()) value["choices"] = field.choices;
            item["fields"].push_back(std::move(value));
        }
        events.push_back(std::move(item));
    }
    return Json{{"events",std::move(events)}}.dump(2);
}

EventDocument ReadEvents(const std::filesystem::path& file)
{
    try { return ParseEvents(ReadText(file)); }
    catch (const std::exception& e) { throw std::runtime_error(file.string() + ": " + e.what()); }
}

void RegisterProjectEvents(EventRegistry& registry, const toy::AssetManager& assets)
{
    if (!GearPaths::IsManaged(assets)) return;
    const auto file = assets.ResolvePath(toy::Mount::KitGear, "Events.json");
    if (std::filesystem::exists(file)) ReadEvents(file).RegisterInto(registry);
}

EventRegistry ProjectEvents(const std::filesystem::path& game)
{
    EventRegistry registry;
    const auto file = game / "KitGear/Events.json";
    if (!game.empty() && std::filesystem::exists(file)) ReadEvents(file).RegisterInto(registry);
    return registry;
}

void EventFile::Open(const std::filesystem::path& path)
{
    EventFile next;
    next.file = path;
    if (std::filesystem::exists(path))
    {
        next.source = ReadText(path);
        next.data = next.baseline = ParseEvents(*next.source);
    }
    *this = std::move(next);
}

void EventFile::Save()
{
    if (file.empty()) throw std::logic_error("Open an event file before saving");
    SaveJsonDocument(file, source, EventsJson(data), Dirty());
    baseline = data;
}
}
