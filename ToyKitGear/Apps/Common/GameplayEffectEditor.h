#pragma once
#include "KitGameplay/GameplayEffect.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <climits>

namespace toy::kit::gear {
inline void EditGameplayEffects(std::vector<GameplayEffectDesc>& effects)
{
    for (int i = 0; i < int(effects.size()); ++i)
    {
        ImGui::PushID(i);
        ImGui::DragInt(Label("HP restored"), &effects[i].amount, 1, 1, INT_MAX, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(effects.size() == 1);
        const bool remove = ImGui::Button(Label("Remove"));
        ImGui::EndDisabled();
        ImGui::PopID();
        if (remove)
        {
            effects.erase(effects.begin()+i);
            break;
        }
    }
    if (ImGui::Button(Label("Add HP recovery")))
    {
        effects.emplace_back();
    }
}
} // namespace toy::kit::gear
