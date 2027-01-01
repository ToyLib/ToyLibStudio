#pragma once

#include "KitCharacter/Definition/CharacterFile.h"
#include "../EventFilterEditor.h"
#include <algorithm>
#include <limits>
#include <imgui.h>
#include <imgui_stdlib.h>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace character_designer::parameters {

using namespace toy::kit::character;
inline constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;

inline void Integers(const char* title, toy::IntParameters& parameters, std::string& name, bool health = false)
{
    ImGui::PushID(title);
    ImGui::SeparatorText(title);
    int index = 0;
    for (auto& [key, value] : parameters.values)
    {
        if (health && (key == "maxHp" || key == "despawnOnDeath"))
        {
            continue;
        }
        ImGui::PushID(index++);
        ImS64 input = value;
        ImGui::SetNextItemWidth(120);
        if (ImGui::InputScalar("##value", ImGuiDataType_S64, &input))
        {
            value = static_cast<int>(std::clamp<ImS64>(input, std::numeric_limits<int>::min(),
                                                       std::numeric_limits<int>::max()));
        }
        ImGui::SameLine();
        const bool remove = toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true);
        ImGui::SameLine();
        ImGui::TextUnformatted(key.c_str());
        ImGui::PopID();
        if (remove)
        {
            parameters.values.erase(key);
            break;
        }
    }
    ImGui::InputText(Label("Key"), &name);
    ImGui::BeginDisabled(name.empty() || parameters.values.contains(name) ||
                         (health && (name == "maxHp" || name == "despawnOnDeath")));
    if (ImGui::Button(Label("Add parameter")))
    {
        parameters.values.emplace(name, 0);
        name.clear();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

// 役割変更とチェックボックスで同じ制約を使い、既存の攻撃設定は可能な限り維持する。
inline void SetMelee(CharacterDesc& c, bool requested)
{
    using namespace toy::kit;
    const auto requirement = CombatRequirementFor(c.role);
    const bool enabled = requirement == CombatRequirement::Required ||
                         (requirement == CombatRequirement::Optional && requested);
    if (!enabled)
    {
        c.combat.reset();
    }
    else if (!c.combat)
    {
        c.combat.emplace();
    }
}

inline void ChangeRole(CharacterDesc& c, CharacterRole role)
{
    if (role == c.role)
    {
        return;
    }
    c.player.reset();
    c.interaction.reset();
    if (role == CharacterRole::None)
    {
        c.sceneSlots.clear();
    }
    if (role != CharacterRole::Enemy && role != CharacterRole::Companion)
    {
        c.RemoveActions<toy::kit::WindowMeleeDesc>();
        c.RemoveActions<toy::kit::RushDesc>();
        c.RemoveActions<toy::kit::ProjectileAttackDesc>();
    }
    c.role = role;
    if (!c.UsesAgentMovement())
    {
        c.turnSpeedDegPerSec = toy::kit::DefaultTurnSpeedDegPerSec;
    }
    SetMelee(c, c.combat.has_value());
}

inline void SceneSlots(CharacterDesc& actor, const toy::kit::EventRegistry& registry,
                       const std::vector<toy::kit::SlotSource>& sources)
{
    using namespace toy::kit;
    ImGui::PushID("SceneSlots");
    ImGui::SeparatorText(Tr("Scene slots"));
    auto& slots = actor.sceneSlots;
    for (size_t i = 0; i < slots.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));
        auto& slot = slots[i];
        gear::EditEventFilter(registry, slot.when, EventUse::SceneSlot);
        auto label = [](const SlotSource& source) -> std::string {
            if (source.kind == SourceKind::All)
            {
                return Tr("All sources");
            }
            if (source.kind == SourceKind::Self)
            {
                return Tr("This instance");
            }
            return std::string(source.kind == SourceKind::Definition ? Tr("Definition ID") : Tr("Placement ID"))
                + " / " + source.id;
        };
        if (ImGui::BeginCombo(Label("Signal source"), label(slot.source).c_str()))
        {
            for (const auto& source : sources)
            {
                if (ImGui::Selectable(label(source).c_str(), slot.source == source))
                {
                    slot.source = source;
                }
            }
            ImGui::EndCombo();
        }
        bool remove = ImGui::SmallButton(Label("Remove"));
        ImGui::Separator();
        ImGui::PopID();
        if (remove)
        {
            slots.erase(slots.begin() + i);
            break;
        }
    }
    if (ImGui::Button(Label("Add scene slot")))
    {
        slots.emplace_back();
    }
    try
    {
        ValidateSceneSlots(slots, &registry);
        character::ValidateSlotSources(actor, sources);
    }
    catch (const std::exception& e) { gear::EventProblem(e.what()); }
    ImGui::PopID();
}

inline void Player(CharacterDesc& c)
{
    ImGui::SeparatorText(Tr("Player"));
    ImGui::BeginDisabled(!c.player);
    if (ImGui::Button(Label("Reset player settings")))
    {
        c.player.reset();
    }
    ImGui::SetItemTooltip("%s", Tr("Clears all control clips, camera and lock-on settings."));
    ImGui::EndDisabled();
    auto control = c.ResolvePlayer();
    bool changed = ImGui::Checkbox(Label("Orbit wall collision"), &control.orbitWallCollision);
    ImGui::SetItemTooltip("%s", Tr("Pulls the camera in front of walls during free movement."));
    changed |= ImGui::Checkbox(Label("Follow wall collision"), &control.followWallCollision);
    ImGui::SetItemTooltip("%s", Tr("Pulls the camera in front of walls while locked on."));
    changed |= ImGui::SliderFloat(Label("Orbit distance scale"), &control.orbitDistanceScale, .1f, 5.f);
    changed |= ImGui::SliderFloat(Label("Follow camera distance"), &control.followDistance, .1f, 100.f);
    changed |= ImGui::SliderFloat(Label("Follow camera height"), &control.followHeight, 1.f, 10.f);
    changed |= ImGui::SliderFloat(Label("Follow look distance"), &control.followTargetDistance, 0.f, 100.f);
    changed |= ImGui::DragFloat(Label("Blend to battle idle (s)"), &control.battleIdleBlendSec, .01f, 0.f,
                                std::numeric_limits<float>::max(), "%.2f", ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::DragFloat(Label("Blend to idle (s)"), &control.idleBlendSec, .01f, 0.f,
                                std::numeric_limits<float>::max(), "%.2f", ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::Checkbox(Label("Inherit follow view"), &control.inheritFollowView);
    const char* defaultLabel = control.lockOn.has_value() ? Tr("Default") : c.ResolveLockOn() ? Tr("Default (On)") : Tr("Default (Off)");
    const char* modes[] = {defaultLabel, Tr("On"), Tr("Off")};
    int mode = !control.lockOn.has_value() ? 0 : *control.lockOn ? 1 : 2;
    if (ImGui::Combo(Label("Lock on"), &mode, modes, 3))
    {
        control.lockOn = mode == 0 ? std::nullopt : std::optional<bool>(mode == 1);
        changed = true;
    }
    if (changed)
    {
        c.player = control;
    }
    if (c.ResolveLockOn())
    {
        bool edited = ImGui::SliderFloat(Label("Break distance"), &control.breakDistance, 1, 100, "%.1f", clamp);
        edited |= ImGui::SliderFloat(Label("Lost grace (s)"), &control.lostGraceSec, 0, 5, "%.2f", clamp);
        if (edited)
        {
            c.player = control;
        }
    }
    if (!c.combat)
    {
        ImGui::TextWrapped("%s", Tr("Melee attack is off, so normal attacks are disabled."));
    }
}

inline void Knockback(toy::Knockback& knockback)
{
    ImGui::Checkbox(Label("Knockback"), &knockback.enabled);
    ImGui::SetItemTooltip("%s", Tr("Pushes the target when a hit reduces its HP."));
    if (!knockback.enabled)
    {
        return;
    }
    ImGui::SliderFloat(Label("Knockback distance"), &knockback.distance, 0, 20, "%.2f", clamp);
    ImGui::SliderFloat(Label("Knockback duration (s)"), &knockback.duration, 0.01f, 5, "%.2f", clamp);
}

inline void Targeting(AgentSettings& b)
{
    ImGui::SeparatorText(Tr("Agent / Targeting"));
    ImGui::SliderFloat(Label("Detection distance (m)"), &b.detectionDistance, 1, 100, "%.1f", clamp);
    ImGui::SetItemTooltip("%s", Tr("Range limit for choosing a new target. Set sight under Sensor."));
    auto& t = b.targeting;
    using namespace toy::kit;
    if (ImGui::BeginCombo(Label("Target policy"), TargetPolicyNames[static_cast<int>(t.policy)]))
    {
        for (auto value : {TargetPolicy::Nearest, TargetPolicy::LowestHp})
        {
            if (ImGui::Selectable(TargetPolicyNames[static_cast<int>(value)], t.policy == value))
            {
                t.policy = value;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SliderFloat(Label("Switch cooldown (s)"), &t.switchCooldownSec, 0, 10, "%.2f", clamp);
    ImGui::SetItemTooltip("%s", Tr("Time before switching again after changing the target to retaliate."));
}

} // namespace character_designer::parameters
