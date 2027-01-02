#pragma once

#include "KitScene/Environment/EnvironmentDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <iterator>

namespace toy::kit::gear::mesh
{
inline bool EditStyle(MeshRenderStyle& style, MeshRenderOverride* entry)
{
    bool changed{};
    auto field = [&](auto& value, auto member, auto draw)
    {
        if (!entry)
        {
            changed |= draw(value);
            return;
        }
        auto& setting = entry->*member;
        bool custom = setting.has_value();
        if (ImGui::Checkbox("##custom", &custom))
        {
            if (custom)
            {
                setting = value;
            }
            else
            {
                setting.reset();
            }
            changed = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!custom);
        auto current = setting.value_or(value);
        if (draw(current))
        {
            setting = current;
            changed = true;
        }
        ImGui::EndDisabled();
    };
    ImGui::PushID("toon");
    field(style.toon, &MeshRenderOverride::toon, [](bool& value)
    {
        return ImGui::Checkbox(Label("Toon"), &value);
    });
    ImGui::SetItemTooltip("%s", Tr("Draws shading in steps. The outline can be shown even when Toon is off."));
    ImGui::PopID();
    ImGui::PushID("factor");
    field(style.outlineFactor, &MeshRenderOverride::outlineFactor, [](float& factor)
    {
        float width = (factor - 1.f) * 100.f;
        if (!ImGui::DragFloat(Label("Outline width"), &width, .01f, -10.f, 20.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))
        {
            return false;
        }
        factor = 1.f + width / 100.f;
        return true;
    });
    ImGui::SetItemTooltip("%s", Tr("Scale of the outline model. 0% or less hides it. Try 0.1-1% first."));
    ImGui::PopID();
    ImGui::PushID("color");
    field(style.outlineColor, &MeshRenderOverride::outlineColor, [](Vector3& color)
    {
        return ImGui::ColorEdit3(Label("Outline color"), &color.x);
    });
    ImGui::PopID();
    return changed;
}

inline bool EditRendering(MeshRendering& rendering, std::string& id)
{
    if (!ImGui::CollapsingHeader(Label("Mesh rendering")))
    {
        return false;
    }
    bool changed = EditStyle(rendering.defaults, nullptr);
    ImGui::TextWrapped("%s", Tr("Check the left box to override a setting for this character."));
    ImGui::InputText(Label("Character ID"), &id);
    ImGui::BeginDisabled(!DefinitionPaths::ValidId(id) || rendering.characterOverrides.contains(id));
    if (ImGui::Button(Label("Add")))
    {
        rendering.characterOverrides.try_emplace(id);
        id.clear();
        changed = true;
    }
    ImGui::EndDisabled();
    for (auto it = rendering.characterOverrides.begin(); it != rendering.characterOverrides.end();)
    {
        ImGui::PushID(it->first.c_str());
        bool open = ImGui::TreeNode(it->first.c_str());
        ImGui::SameLine();
        bool remove = ImGui::SmallButton(Label("Remove"));
        if (open)
        {
            changed |= EditStyle(rendering.defaults, &it->second);
            ImGui::TreePop();
        }
        ImGui::PopID();
        changed |= remove;
        it = remove ? rendering.characterOverrides.erase(it) : std::next(it);
    }
    return changed;
}
}
