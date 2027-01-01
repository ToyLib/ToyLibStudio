#include "KitEvent/EventDocument.h"
#include "../KitStudio/Document/JsonDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../JsonKeys.h"
#include <stdexcept>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
}

EventRegistry EventDocument::Build(EventRegistry base) const
{
    for (const auto& event : events)
    {
        base.Register(event);
    }
    return base;
}

void EventDocument::Validate() const
{
    Build();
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
                        ParseEventScope(item.value("scope","Scene"))};
        if (item.contains("fields"))
        {
            for (const auto& field : item.at("fields").get_ref<const Json::array_t&>())
            {
                detail::CheckKeys(field, {"name","type","required","choices"});
                event.fields.push_back({field.at("name").get<std::string>(),
                    ParseEventFieldType(field.at("type").get<std::string>()),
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
        if (!event.description.empty())
        {
            item["description"] = event.description;
        }
        if (event.defaultScope != EventScope::Scene)
        {
            item["scope"] = ToString(event.defaultScope);
        }
        for (const auto& field : event.fields)
        {
            Json value{{"name", field.name}, {"type", ToString(field.type)}};
            if (!field.required)
            {
                value["required"] = false;
            }
            if (!field.choices.empty())
            {
                value["choices"] = field.choices;
            }
            item["fields"].push_back(std::move(value));
        }
        events.push_back(std::move(item));
    }
    return Json{{"events",std::move(events)}}.dump(2);
}

EventDocument ReadEvents(const std::filesystem::path& file)
{
    try { return ParseEvents(ReadJsonSource(file)); }
    catch (const std::exception& e) { throw std::runtime_error(file.string() + ": " + e.what()); }
}

void RegisterProjectEvents(EventRegistry& registry, const DefinitionPaths& paths)
{
    if (!paths.Enabled())
    {
        return;
    }
    const auto file = paths.Source(DefinitionPaths::Events());
    if (std::filesystem::exists(file))
    {
        registry = ReadEvents(file).Build(registry);
    }
}

EventRegistry ProjectEvents(const DefinitionPaths& paths)
{
    EventRegistry registry;
    const auto file = paths.Source(DefinitionPaths::Events());
    if (!paths.DataRoot().empty() && std::filesystem::exists(file))
    {
        registry = ReadEvents(file).Build(registry);
    }
    return registry;
}

void EventFile::Open(const std::filesystem::path& path)
{
    EventFile next;
    next.file = path;
    if (std::filesystem::exists(path))
    {
        next.source = ReadJsonSource(path);
        next.data = next.baseline = ParseEvents(*next.source);
    }
    *this = std::move(next);
}

bool EventFile::ChangedOnDisk() const
{
    if (!std::filesystem::exists(file))
    {
        return source.has_value();
    }
    return !source || ReadJsonSource(file) != *source;
}

void EventFile::Save(const DefinitionPaths& paths)
{
    if (file != paths.RequireDefinitionFile(DefinitionPaths::Events()))
    {
        throw std::runtime_error("Invalid events destination");
    }
    if (file.empty())
    {
        throw std::logic_error("Open an event file before saving");
    }
    SaveJsonDocument(file, source, EventsJson(data), Dirty());
    baseline = data;
}
}
