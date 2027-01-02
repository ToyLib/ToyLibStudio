#pragma once
#include "KitGameplay/Interaction/InteractionSpec.h"
#include "KitGameplay/Item/ItemJson.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <optional>

namespace toy::kit::gear {
inline void EditInteraction(std::optional<InteractionSpec>& spec, InteractionKind kind, const DefinitionPaths* paths = nullptr)
{
    ImGui::PushID("Interaction");
    const bool collect = kind == InteractionKind::Collect;
    bool configured = spec.has_value();
    if (ImGui::Checkbox(Label("Configure interaction"), &configured))
    {
        if (configured)
        {
            spec = InteractionSpec::Create(kind, Tr(collect ? "Pick up" : "Talk"));
        }
        else
        {
            spec.reset();
        }
    }
    if (spec)
    {
        if (collect)
        {
            bool pickup = spec->IsCollect();
            if (ImGui::Checkbox(Label("Collect"), &pickup))
            {
                spec->signal = pickup ? Events::Item::Collected : Events::Interaction::Activated;
                spec->itemId.clear();
            }
        }
        else
        {
            ImGui::LabelText(Label("Type"), "%s", Tr("Conversation"));
        }
        if (spec->IsCollect() && ImGui::BeginCombo(Label("Item ID"), spec->itemId.c_str()))
        {
            if (paths)
            {
                for (const auto& id : ItemIds(*paths))
                {
                    if (ImGui::Selectable(id.c_str(), id == spec->itemId))
                    {
                        spec->itemId = id;
                    }
                }
            }
            ImGui::EndCombo();
        }
        ImGui::InputText(Label("Prompt"), &spec->prompt);
        if (ImGui::InputFloat(Label("Interaction radius"), &spec->radius))
        {
            spec->radius = std::max(.01f, spec->radius);
        }
        ImGui::Checkbox(Label("Require grounded"), &spec->requireGrounded);
        ImGui::Checkbox(Label("Enabled by default"), &spec->enabled);
        ImGui::SeparatorText(Tr("Signal"));
        ImGui::LabelText(Label("Emitted signal"), "%s", spec->signal.c_str());
    }
    ImGui::PopID();
}

} // namespace toy::kit::gear
