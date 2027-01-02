#pragma once

#include "Project.h"
#include "BehaviorDesigner.h"
#include "KitCharacter/Definition/ColliderLimits.h"
#include "Asset/Geometry/Mesh.h"
#include "Animation/AnimationPlayer.h"
#include "Asset/Animation/AnimationClip.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>

namespace character_designer
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct CollisionPanel
{
    CharacterDesc& character;
    const CharacterDesc& defaults;
    toy::SkeletalMeshComponent* skin{};
    int clip{};

    void ColliderEditor(const char* label, const char* tooltip, Collider& collider, const Collider& defaults)
    {
        const bool open = ImGui::TreeNode(label);
        ImGui::SetItemTooltip("%s", tooltip);
        if (!open)
        {
            return;
        }
        using toy::kit::ColliderLimits;
        ImGui::DragFloat3(Label("Offset"), collider.offset.data(), .01f,
                          -ColliderLimits::kMaxOffset, ColliderLimits::kMaxOffset, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Offsets the collider box (X, Y, Z).\nIn model units; it follows the character's Scale."));
        ImGui::DragFloat3(Label("Scale"), collider.scale.data(), .01f,
                          ColliderLimits::MinimumScale(false), ColliderLimits::kMaxScale, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Multiplies the box derived from the model size (X: width, Y: height, Z: depth)."));
        if (ImGui::SmallButton(Label("Revert collider")))
        {
            collider = defaults;
        }
        ImGui::SetItemTooltip("%s", Tr("Restores the values from the last load, model selection or save."));
        ImGui::TreePop();
    }

    template<class Part>
    void EditParts(std::vector<Part>& parts, const char* prefix, const char* add)
    {
        ImGui::PushID(prefix);
        if (ImGui::Button(add))
        {
            Part next;
            for (size_t n = 1; ; ++n)
            {
                next.id = prefix + std::to_string(n);
                const auto used = [&](const auto& part) { return part.id == next.id; };
                if (!std::ranges::any_of(character.hurtboxes, used) &&
                    (!character.combat || !std::ranges::any_of(character.combat->hitboxes, used)))
                {
                    break;
                }
            }
            parts.push_back(next);
        }
        for (size_t i = 0; i < parts.size(); ++i)
        {
            auto& part = parts[i];
            ImGui::PushID(static_cast<int>(i));
            const bool open = ImGui::TreeNode("part", "%s", part.id.c_str());
            if (open)
            {
                const auto previous = part.id;
                ImGui::InputText("ID", &part.id);
                if (ImGui::BeginCombo(Label("Bone"), part.bone.empty() ? Tr("Actor") : part.bone.c_str()))
                {
                    if (ImGui::Selectable(Tr("Actor"), part.bone.empty()))
                    {
                        part.bone.clear();
                    }
                    for (const auto& [name, index] : skin->GetMesh()->BoneIndices())
                    {
                        if (!name.empty() && ImGui::Selectable(name.c_str(), name == part.bone))
                        {
                            part.bone = name;
                        }
                    }
                    ImGui::EndCombo();
                }
                const bool boneLocal = !part.bone.empty();
                using toy::kit::ColliderLimits;
                const float step = boneLocal ? .0001f : .01f;
                const char* format = boneLocal ? "%.4f" : "%.2f";
                ImGui::DragFloat3(Label("Offset"), part.box.offset.data(), step,
                                  -ColliderLimits::kMaxOffset, ColliderLimits::kMaxOffset, format, ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat3(Label(boneLocal ? "Radius" : "Scale"), part.box.scale.data(),
                                  step, ColliderLimits::MinimumScale(boneLocal), ColliderLimits::kMaxScale, format, ImGuiSliderFlags_AlwaysClamp);
                if constexpr (std::is_same_v<Part, toy::kit::HurtboxDesc>)
                {
                    ImGui::DragFloat(Label("Damage multiplier"), &part.damageMultiplier, .05f, 0.f, FLT_MAX,
                                     "%.2f", ImGuiSliderFlags_AlwaysClamp);
                }
                ImGui::BeginDisabled(parts.size() == 1);
                const bool remove = ImGui::SmallButton(Label("Remove"));
                ImGui::EndDisabled();
                if constexpr (std::is_same_v<Part, toy::kit::HitboxDesc>)
                {
                    for (auto& window : character.combat->windows)
                    {
                        if (remove)
                        {
                            std::erase(window.hitboxes, previous);
                        }
                        else if (previous != part.id)
                        {
                            std::replace(window.hitboxes.begin(), window.hitboxes.end(), previous, part.id);
                        }
                    }
                }
                ImGui::TreePop();
                if (remove)
                {
                    parts.erase(parts.begin() + i);
                    ImGui::PopID();
                    break;
                }
            }
            ImGui::PopID();
        }
        ImGui::PopID();
    }

    void EditWindows(toy::kit::CombatDesc& combat)
    {
        ImGui::SeparatorText(Tr("Hit windows"));
        if (ImGui::Button(Label("Add hit window")))
        {
            combat.windows.push_back({clip, 0.f, 1.f, {combat.hitboxes.front().id}});
        }
        const auto& clips = skin->GetMesh()->GetAnimationClips();
        for (size_t i = 0; i < combat.windows.size(); ++i)
        {
            auto& window = combat.windows[i];
            ImGui::PushID(static_cast<int>(i));
            const auto name = [&](int index)
            {
                return std::to_string(index) + " " + (static_cast<size_t>(index) < clips.size()
                    ? clips[index].mName : Tr("Invalid clip"));
            };
            if (ImGui::BeginCombo(Label("Clip"), name(window.clip).c_str()))
            {
                for (int n = 0; n < static_cast<int>(clips.size()); ++n)
                {
                    if (ImGui::Selectable(name(n).c_str(), window.clip == n))
                    {
                        window.clip = n;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SliderFloat(Label("Start"), &window.start, 0.f, 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat(Label("End"), &window.end, 0.f, 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            for (const auto& part : combat.hitboxes)
            {
                bool selected = std::ranges::find(window.hitboxes, part.id) != window.hitboxes.end();
                if (ImGui::Checkbox(part.id.c_str(), &selected))
                {
                    if (selected)
                    {
                        window.hitboxes.push_back(part.id);
                    }
                    else
                    {
                        std::erase(window.hitboxes, part.id);
                    }
                }
            }
            const bool remove = ImGui::SmallButton(Label("Remove"));
            ImGui::PopID();
            ImGui::Separator();
            if (remove)
            {
                combat.windows.erase(combat.windows.begin() + i);
                break;
            }
        }
    }

    void Colliders()
    {
        auto& c = character;
        ImGui::SeparatorText(Tr("Collider   /   X Y Z"));
        if (!skin->GetMesh())
        {
            return;
        }
        ColliderEditor(Label("Body"), Tr("Body collider."), c.body, defaults.body);
        EditParts(c.hurtboxes, "hurt", Label("Add hurtbox"));
        if (c.combat)
        {
            ImGui::TextDisabled("%s", Tr("Area the attack hits. Active only during the attack motion."));
            EditParts(c.combat->hitboxes, "hit", Label("Add hitbox"));
            EditWindows(*c.combat);
        }
    }

    void Sensor()
    {
        auto& c = character;
        ImGui::SeparatorText(Tr("Vision"));
        ImGui::SliderFloat(Label("FOV"), &c.vision.fov, 1, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Field of view in front (degrees)."));
        ImGui::SliderFloat(Label("Distance"), &c.vision.distance, 1, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Maximum sight distance."));
        ImGui::SliderFloat(Label("Near distance"), &c.vision.nearDistance, 0, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Within this range, targets behind are detected too (yellow circle).\n0 disables it. The radius is capped at Distance."));
        ImGui::Checkbox(Label("Require LOS"), &c.vision.requireLOS);
        ImGui::SetItemTooltip("%s", Tr("On ignores targets hidden by walls or ground, even nearby.\nThe guide does not account for obstacles."));
    }
};
}
