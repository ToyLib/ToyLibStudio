#pragma once
#include "KitEvent/EventFilter.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>

namespace toy::kit::gear {
inline bool EditEventFields(EventPayload& fields, const char* addLabel)
{
    bool changed = false;
    for (auto it = fields.begin(); it != fields.end(); ++it)
    {
        auto& value = it->second;
        ImGui::PushID(it->first.c_str());
        auto key = it->first;
        if (ImGui::InputText(Label("Filter field"), &key, ImGuiInputTextFlags_EnterReturnsTrue) &&
            !key.empty() && !fields.contains(key))
        {
            auto node = fields.extract(it);
            node.key() = key;
            fields.insert(std::move(node));
            ImGui::PopID();
            return true;
        }
        int type = static_cast<int>(value.index());
        if (ImGui::Combo(Label("Type"), &type, "Boolean\0Integer\0Number\0String\0"))
        {
            const EventValue defaults[] = {false, std::int64_t{}, 0.0, std::string{}};
            value = defaults[type];
            changed = true;
        }
        switch (value.index())
        {
            case 0: changed |= ImGui::Checkbox(Label("Value"), &std::get<bool>(value)); break;
            case 1: changed |= ImGui::InputScalar(Label("Value"), ImGuiDataType_S64, &std::get<std::int64_t>(value)); break;
            case 2: changed |= ImGui::InputDouble(Label("Value"), &std::get<double>(value)); break;
            case 3: changed |= ImGui::InputText(Label("Value"), &std::get<std::string>(value)); break;
        }
        const bool remove = ImGui::SmallButton(Label("Remove field"));
        ImGui::PopID();
        if (remove)
        {
            fields.erase(it);
            return true;
        }
    }
    if (ImGui::SmallButton(Label(addLabel)))
    {
        std::string key = "field";
        for (int i = 2; fields.contains(key); ++i) key = "field" + std::to_string(i);
        fields.emplace(key, std::string{});
        return true;
    }
    return changed;
}

inline bool EditEventFilter(EventFilter& when)
{
    bool changed = ImGui::InputText(Label("Event"), &when.event);
    if (ImGui::InputInt(Label("Event count"), &when.count))
    {
        when.count = std::max(1, when.count);
        changed = true;
    }
    return EditEventFields(when.filter, "+ Filter") || changed;
}
}
