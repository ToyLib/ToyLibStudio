#pragma once

#include "GearEditor/Environment/LocalLightEditor.h"
#include "GearEditor/PreviewGuides.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include "Asset/Geometry/Mesh.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace character_designer {

class LightPanel
{
    using Lights = std::vector<toy::kit::CharacterLightDesc>;
    std::vector<std::string> bones;
    std::vector<toy::PointLightComponent*> slots;
    bool guides{true};

public:
    void Load(toy::SkeletalMeshComponent& skin, const Lights& lights)
    {
        bones.clear();
        for (const auto& [name, index] : skin.GetMesh()->BoneIndices())
        {
            if (!name.empty())
            {
                bones.push_back(name);
            }
        }
        std::sort(bones.begin(), bones.end());
        SyncCharacterLights(*skin.GetOwner(), lights, slots);
    }

    std::string Issue(const Lights& lights) const
    {
        for (const auto& entry : lights)
        {
            if (!entry.bone.empty() && !std::binary_search(bones.begin(), bones.end(), entry.bone))
            {
                return Tr("Reselect where the light is attached in Appearance. Missing bone: ") + entry.bone;
            }
        }
        return {};
    }

    void Draw(toy::SkeletalMeshComponent& skin, Lights& lights)
    {
        using namespace toy::kit;
        ImGui::SeparatorText(Tr("Lights"));
        bool changed = false;
        auto uniqueName = [&](std::string base) {
            auto name = base;
            for (int i = 2; std::ranges::any_of(lights, [&](const auto& e) { return e.light.name == name; }); ++i)
            {
                name = base + std::to_string(i);
            }
            return name;
        };
        if (ImGui::Button(Label("Add point light")))
        {
            lights.push_back({.light = {.name = uniqueName("Point")}});
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Add spot light")))
        {
            lights.push_back({.light = {.name = uniqueName("Spot"), .type = LocalLightType::Spot,
                                       .position = Vector3(0, 5, 0), .target = Vector3::Zero}});
            changed = true;
        }
        ImGui::Checkbox(Label("Light guides"), &guides);
        for (size_t i = 0; i < lights.size(); ++i)
        {
            auto& entry = lights[i];
            ImGui::PushID(static_cast<int>(i));
            bool remove = false;
            if (ImGui::TreeNodeEx(Label("Light"), ImGuiTreeNodeFlags_DefaultOpen, "%zu  %s", i + 1, entry.light.name.c_str()))
            {
                auto& bone = entry.bone;
                if (ImGui::BeginCombo(Label("Attach to"), bone.empty() ? Tr("Actor") : bone.c_str()))
                {
                    if (ImGui::Selectable(Label("Actor##Attach"), bone.empty()))
                    {
                        bone.clear();
                        changed = true;
                    }
                    for (const auto& name : bones)
                    {
                        if (ImGui::Selectable(name.c_str(), bone == name))
                        {
                            bone = name;
                            changed = true;
                        }
                        if (bone == name)
                        {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::TextWrapped("%s", Tr("Position and Target are local to the attach point."));
                changed |= gear::EditLocalLight(entry.light);
                remove = toy::kit::gear::editor::DangerButton(Label("Remove light"));
                ImGui::TreePop();
            }
            ImGui::PopID();
            if (remove)
            {
                lights.erase(lights.begin() + i);
                changed = true;
                break;
            }
        }
        if (changed)
        {
            SyncCharacterLights(*skin.GetOwner(), lights, slots);
        }
    }

    void DrawGuides(const studio::PreviewGuides& view, const Lights& lights) const
    {
        if (!guides)
        {
            return;
        }
        for (size_t i = 0; i < slots.size(); ++i)
        {
            Matrix4 world;
            if (slots[i]->LightWorld(world))
            {
                toy::kit::gear::DrawLightGuide(view, lights[i].light, world);
            }
        }
    }
};

} // namespace character_designer
