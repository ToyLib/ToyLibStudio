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

inline void Player(CharacterDesc& c)
{
    ImGui::SeparatorText("Player");
    ImGui::Checkbox("Orbit wall collision", &c.player.orbitWallCollision);
    ImGui::SetItemTooltip("自由移動中、壁があるとカメラを手前に寄せます。");
    ImGui::Checkbox("Follow wall collision", &c.player.followWallCollision);
    ImGui::SetItemTooltip("ロックオン中、壁があるとカメラを手前に寄せます。");
    ImGui::Checkbox("Lock on", &c.player.lockOn);
    if (c.player.lockOn)
    {
        ImGui::SliderFloat("Break distance", &c.player.breakDistance, 1, 100, "%.1f", clamp);
        ImGui::SliderFloat("Lost grace (s)", &c.player.lostGraceSec, 0, 5, "%.2f", clamp);
    }
    if (!c.combat.enabled)
    {
        ImGui::TextWrapped("Combat stats がオフのため、通常攻撃は無効です。");
    }
}

inline void Stats(CharacterDesc& c)
{
    ImS64 hp = c.combat.hp;
    if (ImGui::InputScalar("HP", ImGuiDataType_S64, &hp))
    {
        c.combat.hp = static_cast<int>(std::clamp<ImS64>(hp, 1, std::numeric_limits<int>::max()));
    }
    ImGui::SetItemTooltip("最大 HP です。");
    if (c.role == CharacterRole::Companion || c.role == CharacterRole::Enemy)
    {
        ImGui::Checkbox("Despawn on death", &c.combat.despawnOnDeath);
        ImGui::SetItemTooltip("OFF では死亡モーションの最後の姿勢で残ります。退場するまで同じ枠の敵は再出現しません。");
    }
    ImGui::Checkbox("Knockback", &c.combat.knockback.enabled);
    ImGui::SetItemTooltip("攻撃が命中したときに相手を押し出します。");
    if (!c.combat.knockback.enabled)
    {
        return;
    }
    ImGui::SliderFloat("Knockback distance", &c.combat.knockback.distance, 0, 20, "%.2f", clamp);
    ImGui::SliderFloat("Knockback duration (s)", &c.combat.knockback.duration, 0.01f, 5, "%.2f", clamp);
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
