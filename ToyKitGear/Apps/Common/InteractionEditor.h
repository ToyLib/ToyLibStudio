#pragma once
#include "KitGameplay/InteractionSpec.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <optional>

namespace toy::kit::gear {
inline void EditInteraction(std::optional<InteractionSpec>& spec, bool collect)
{
    ImGui::PushID("Interaction");
    bool configured = spec.has_value();
    if (ImGui::Checkbox(Label("Interaction"), &configured))
    {
        if (configured)
        {
            spec.emplace();
            spec->prompt = Tr(collect ? "Pick up" : "Talk");
            if (collect) spec->signal = Events::Item::Collected;
        }
        else spec.reset();
    }
    if (spec)
    {
        ImGui::Indent();
        if (collect)
        {
            ImGui::SeparatorText(Tr("Collect"));
            ImGui::InputText(Label("Item ID"), &spec->itemId);
        }
        ImGui::Checkbox(Label("Enabled"), &spec->enabled);
        ImGui::InputText(Label("Prompt"), &spec->prompt);
        if (ImGui::InputFloat(Label("Radius"), &spec->radius)) spec->radius = std::max(.01f, spec->radius);
        ImGui::Checkbox(Label("Require grounded"), &spec->requireGrounded);
        ImGui::TextDisabled("Signal: %s", spec->signal.c_str());
        ImGui::Unindent();
    }
    ImGui::PopID();
}

} // namespace toy::kit::gear
