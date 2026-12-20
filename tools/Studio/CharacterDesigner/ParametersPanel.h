#pragma once

#include "KitCharacter/CharacterFile.h"
#include <algorithm>
#include <limits>
#include <imgui.h>
#include <imgui_stdlib.h>

namespace character_designer::parameters {

using namespace toy::kit::character;
inline constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;

inline void Integers(const char* title, toy::IntParameters& parameters, std::string& name)
{
    ImGui::PushID(title);
    ImGui::SeparatorText(title);
    int index = 0;
    for (auto& [key, value] : parameters.values)
    {
        ImGui::PushID(index++);
        ImS64 input = value;
        ImGui::SetNextItemWidth(120);
        if (ImGui::InputScalar("##value", ImGuiDataType_S64, &input))
        {
            value = static_cast<int>(std::clamp<ImS64>(input, std::numeric_limits<int>::min(),
                                                       std::numeric_limits<int>::max()));
        }
        ImGui::SameLine();
        const bool remove = ImGui::SmallButton("Remove");
        ImGui::SameLine();
        ImGui::TextUnformatted(key.c_str());
        ImGui::PopID();
        if (remove)
        {
            parameters.values.erase(key);
            break;
        }
    }
    ImGui::InputText("Key", &name);
    ImGui::BeginDisabled(name.empty() || parameters.values.contains(name));
    if (ImGui::Button("Add parameter"))
    {
        parameters.values.emplace(name, 0);
        name.clear();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

inline void ChangeRole(CharacterDesc& c, toy::kit::CharacterRole role)
{
    using namespace toy::kit;
    if (role == c.role)
    {
        return;
    }
    if (role == CharacterRole::Player)
    {
        const auto& m = c.motions;
        c.player.emplace().motions = c.combat
            ? PlayerMotions{m.idle, m.chase, m.idle, m.strafe, m.attack, m.hitReact, m.death}
            : PlayerMotions{m.idle, m.flee, m.idle, m.flee, m.idle, m.idle, m.idle};
    }
    else
    {
        c.player.reset();
    }
    c.role = role;
    const auto requirement = CombatRequirementFor(role);
    if (requirement == CombatRequirement::Forbidden)
    {
        c.combat.reset();
    }
    else if (requirement == CombatRequirement::Required && !c.combat)
    {
        c.combat.emplace();
    }
}

inline void Player(CharacterDesc& c)
{
    ImGui::SeparatorText("Player");
    ImGui::BeginDisabled(!c.player);
    if (ImGui::Button("Reset player settings"))
    {
        c.player.reset();
    }
    ImGui::SetItemTooltip("操作用の全クリップ、カメラ、ロックオンの指定を解除します。");
    ImGui::EndDisabled();
    auto control = c.ResolvePlayer();
    bool changed = ImGui::Checkbox("Orbit wall collision", &control.orbitWallCollision);
    ImGui::SetItemTooltip("自由移動中、壁があるとカメラを手前に寄せます。");
    changed |= ImGui::Checkbox("Follow wall collision", &control.followWallCollision);
    ImGui::SetItemTooltip("ロックオン中、壁があるとカメラを手前に寄せます。");
    const char* defaultLabel = control.lockOn.has_value() ? "Default" : c.ResolveLockOn() ? "Default (On)" : "Default (Off)";
    const char* modes[] = {defaultLabel, "On", "Off"};
    int mode = !control.lockOn.has_value() ? 0 : *control.lockOn ? 1 : 2;
    if (ImGui::Combo("Lock on", &mode, modes, 3))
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
        bool edited = ImGui::SliderFloat("Break distance", &control.breakDistance, 1, 100, "%.1f", clamp);
        edited |= ImGui::SliderFloat("Lost grace (s)", &control.lostGraceSec, 0, 5, "%.2f", clamp);
        if (edited)
        {
            c.player = control;
        }
    }
    if (!c.combat)
    {
        ImGui::TextWrapped("Melee attack がオフのため、通常攻撃は無効です。");
    }
}

inline void Knockback(toy::Knockback& knockback)
{
    ImGui::Checkbox("Knockback", &knockback.enabled);
    ImGui::SetItemTooltip("命中で相手の HP が減ったときに押し出します。");
    if (!knockback.enabled)
    {
        return;
    }
    ImGui::SliderFloat("Knockback distance", &knockback.distance, 0, 20, "%.2f", clamp);
    ImGui::SliderFloat("Knockback duration (s)", &knockback.duration, 0.01f, 5, "%.2f", clamp);
}

inline void Targeting(AgentSettings& b)
{
    ImGui::SeparatorText("Agent / Targeting");
    ImGui::SliderFloat("Detection distance (m)", &b.detectionDistance, 1, 100, "%.1f", clamp);
    ImGui::SetItemTooltip("新しく対象を選ぶ距離の上限です。視野は Character の Sensor で設定します。");
    auto& t = b.targeting;
    using namespace toy::kit;
    if (ImGui::BeginCombo("Target policy", TargetPolicyNames[static_cast<int>(t.policy)]))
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
    ImGui::SliderFloat("Switch cooldown (s)", &t.switchCooldownSec, 0, 10, "%.2f", clamp);
    ImGui::SetItemTooltip("反撃先を変更後、別の相手に切り替えない時間です。");
}

} // namespace character_designer::parameters
