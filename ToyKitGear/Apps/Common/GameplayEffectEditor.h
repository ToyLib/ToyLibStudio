#pragma once
#include "KitGameplay/GameplayEffect.h"
#include "GearUI/Text.h"
#include <imgui.h>

namespace toy::kit::gear {
inline void EditGameplayEffects(std::vector<GameplayEffectDesc>& effects)
{
    const auto definitions = effect::Definitions();
    for (int i = 0; i < int(effects.size()); ++i)
    {
        ImGui::PushID(i);
        auto& entry = effects[i];
        const auto* current = effect::FindDefinition(entry.type);
        if (ImGui::BeginCombo(Label("Effect type"), current ? Tr(current->label) : Tr("Unknown effect")))
        {
            for (const auto& definition : definitions)
            {
                const bool selected = entry.type == definition.type;
                if (ImGui::Selectable(Label(definition.label), selected) && !selected)
                {
                    entry = definition.Create();
                    current = &definition;
                }
                if (selected)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        if (current)
        {
            ImGui::DragInt(Label("Effect amount"), &entry.amount, 1, current->minimum, current->maximum,
                           "%d", ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::BeginDisabled(effects.size() == 1);
        const bool remove = ImGui::Button(Label("Remove"));
        ImGui::EndDisabled();
        ImGui::PopID();
        if (remove)
        {
            effects.erase(effects.begin() + i);
            break;
        }
    }
    if (ImGui::Button(Label("Add effect")))
    {
        effects.push_back(definitions.front().Create());
    }
}
} // namespace toy::kit::gear
