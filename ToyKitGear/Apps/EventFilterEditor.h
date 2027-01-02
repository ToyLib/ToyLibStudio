#pragma once
#include "GearUI/Theme.h"
#include "KitEvent/EventFilter.h"
#include "KitEvent/EventDocument.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <stdexcept>

namespace toy::kit::gear {
inline void EventProblem(const std::string& text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::Error());
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

inline EventValue InitialValue(const EventFieldDesc& field)
{
    switch (field.type)
    {
        case EventFieldType::Boolean: return false;
        case EventFieldType::Integer: return std::int64_t{};
        case EventFieldType::Number: return 0.0;
        case EventFieldType::String: return field.choices.empty() ? std::string{} : field.choices.front();
    }
    throw std::invalid_argument(Tr("Invalid event field type"));
}

inline EventPayload RequiredFields(const EventDesc& desc)
{
    EventPayload fields;
    for (const auto& field : desc.fields)
    {
        if (field.required)
        {
            fields.emplace(field.name, InitialValue(field));
        }
    }
    return fields;
}

// 同じカテゴリのイベントはレジストリ内で連続する。
inline const EventDesc* EventMenu(const EventRegistry& registry, std::string_view current, EventUse use, bool includeOverrides = false)
{
    const EventDesc* selected = nullptr;
    const auto& definitions = registry.Definitions();
    for (auto it = definitions.begin(); it != definitions.end();)
    {
        auto category = it->first.substr(0,it->first.find('.'));
        const auto prefix = category + ".";
        bool started = false, open = false;
        do
        {
            const auto& [name,desc] = *it;
            const bool visible = includeOverrides || !ScopeMismatch(use,desc.defaultScope);
            if (visible && !started)
            {
                started = true;
                open = ImGui::BeginMenu(category.c_str());
            }
            if (open && visible)
            {
                if (ImGui::MenuItem(name.c_str(),nullptr,name == current))
                {
                    selected = &desc;
                }
                if (ImGui::IsItemHovered() && !desc.description.empty())
                {
                    ImGui::SetTooltip("%s",desc.description.c_str());
                }
            }
            ++it;
        } while (it != definitions.end() && it->first.starts_with(prefix));
        if (open)
        {
            ImGui::EndMenu();
        }
    }
    return selected;
}

inline bool PickEvent(const EventRegistry& registry, std::string& name, EventUse use = EventUse::Slot)
{
    bool changed = false;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##event",name.empty() ? Tr("Select event") : name.c_str()))
    {
        bool overrides = false;
        if (use == EventUse::SceneTransition || use == EventUse::PhaseTransition)
        {
            auto* storage = ImGui::GetStateStorage();
            auto key = ImGui::GetID("includeOverrides");
            overrides = storage->GetBool(key);
            if (ImGui::Checkbox(Label("Include scope overrides"),&overrides))
            {
                storage->SetBool(key,overrides);
            }
        }
        if (auto* desc = EventMenu(registry,name,use,overrides); desc && desc->name != name)
        {
            name = desc->name;
            changed = true;
        }
        ImGui::EndCombo();
    }
    if (!registry.Find(name))
    {
        EventProblem(std::string(Tr("Undefined event"))+"  "+name);
    }
    else if (ScopeMismatch(use,registry.Get(name).defaultScope))
    {
        EventProblem(Tr("This transition requires an explicit scope override."));
    }
    return changed;
}

inline bool EditEventFields(const EventDesc& desc, EventPayload& values, bool payload)
{
    bool changed = false;
    for (const auto& field : desc.fields)
    {
        ImGui::PushID(field.name.c_str());
        auto it = values.find(field.name);
        bool enabled = it != values.end();
        if (payload && field.required)
        {
            ImGui::Text("%s *",field.name.c_str());
            if (!enabled)
            {
                EventProblem(Tr("Required field missing"));
                if (ImGui::SmallButton(Label("Add field")))
                {
                    values.emplace(field.name,InitialValue(field));
                    changed = true;
                }
            }
        }
        else if (ImGui::Checkbox(field.name.c_str(), &enabled))
        {
            if (enabled)
            {
                it = values.emplace(field.name,InitialValue(field)).first;
            }
            else
            {
                values.erase(it);
            }
            changed = true;
        }
        if (enabled)
        {
            auto& value = it->second;
            const auto initial = InitialValue(field);
            if (value.index() != initial.index())
            {
                EventProblem(Tr("Field type changed"));
                if (ImGui::SmallButton(Label("Reset value")))
                {
                    value = initial;
                    changed = true;
                }
            }
            else
            {
                ImGui::SetNextItemWidth(-1);
                switch (field.type)
                {
                    case EventFieldType::Boolean:
                        changed |= ImGui::Checkbox("##value",&std::get<bool>(value));
                        break;
                    case EventFieldType::Integer:
                        changed |= ImGui::InputScalar("##value",ImGuiDataType_S64,&std::get<std::int64_t>(value));
                        break;
                    case EventFieldType::Number:
                        changed |= ImGui::InputDouble("##value",&std::get<double>(value),0,0,"%.12g");
                        break;
                    case EventFieldType::String:
                    {
                        auto& text = std::get<std::string>(value);
                        if (field.choices.empty())
                        {
                            changed |= ImGui::InputText("##value",&text);
                        }
                        else if (ImGui::BeginCombo("##value",text.c_str()))
                        {
                            for (const auto& choice : field.choices)
                            {
                                if (ImGui::Selectable(choice.c_str(),text == choice))
                                {
                                    text = choice;
                                    changed = true;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                }
            }
        }
        ImGui::PopID();
    }
    for (auto it = values.begin(); it != values.end();)
    {
        if (std::ranges::find(desc.fields,it->first,&EventFieldDesc::name) != desc.fields.end())
        {
            ++it;
            continue;
        }
        ImGui::PushID(it->first.c_str());
        EventProblem(std::string(Tr("Unknown field"))+"  "+it->first);
        const bool remove = ImGui::SmallButton(Label("Remove field"));
        ImGui::PopID();
        if (remove)
        {
            it = values.erase(it);
            changed = true;
        }
        else
        {
            ++it;
        }
    }
    try
    {
        if (payload)
        {
            desc.ValidatePayload(values);
        }
        else
        {
            desc.ValidateConditions(values);
        }
    }
    catch (const std::exception& e) { EventProblem(e.what()); }
    return changed;
}

inline bool EditEventFilter(const EventRegistry& registry, EventFilter& when, EventUse use)
{
    bool changed = PickEvent(registry,when.event,use);
    if (changed)
    {
        when.filter.clear();
    }
    if (ImGui::InputInt(Label("Event count"), &when.count))
    {
        when.count = std::max(1, when.count);
        changed = true;
    }
    if (const auto* desc = registry.Find(when.event))
    {
        changed |= EditEventFields(*desc,when.filter,false);
    }
    return changed;
}
}
