#pragma once

#include "KitCharacter/CharacterFile.h"
#include <algorithm>
#include <imgui.h>

namespace character_designer::parameters {

using namespace toy::kit::character;
inline constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;

inline bool ParameterSlider(auto& desc, const auto& p)
{
    const bool changed = ImGui::SliderFloat(p.label, &(desc.*p.member), p.min, p.max, "%.2f", clamp);
    ImGui::SetItemTooltip("%s", p.help);
    return changed;
}

inline void Player(CharacterData& c)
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
    if (!c.hasCombat) ImGui::TextWrapped("Combat stats がオフのため、通常攻撃は無効です。");
}

inline void Companion(CharacterData& c, bool stateFollow = false)
{
    ImGui::SeparatorText("Companion");
    auto& f = c.companion;
    if (stateFollow) ImGui::TextWrapped("追従開始・停止距離は Behavior Designer の FollowLeader で設定します。");
    else
    {
        ImGui::SliderFloat("Follow distance", &f.followDistance, 0, 100, "%.1f", clamp);
        ImGui::SliderFloat("Stop distance", &f.stopDistance, 0, 100, "%.1f", clamp);
    }
    ImGui::SliderFloat("Max leader distance", &f.maxLeaderDistance, 0, 100, "%.1f", clamp);
    ImGui::SliderFloat("Return distance", &f.returnDistance, 0, 100, "%.1f", clamp);
    ImGui::TextWrapped("Max を超えると戦闘を中断し Return まで合流します。");
    if (!f.ValidRegroup()) ImGui::TextWrapped("0 < Return < Max にしてください。");
    else if (!stateFollow && !f.IsValid()) ImGui::TextWrapped("Stop < Follow <= Return < Max にしてください。");
}

inline void Flee(BehaviorData& b)
{
    ImGui::SeparatorText("Flee and observe");
    auto& f = b.flee;
    for (const auto& p : FleeParameters)
    {
        if (!ParameterSlider(f, p)) continue;
        // 最小値・最大値が逆転したら、操作中の端を優先して反対側を合わせる。
        auto pair = [&](float& low, float& high)
        {
            if (low <= high) return;
            if (&(f.*p.member) == &low) high = low;
            else low = high;
        };
        pair(f.fleeDurationMin, f.fleeDurationMax);
        pair(f.observeDurationMin, f.observeDurationMax);
    }
    if (f.stopRange >= f.resumeFleeDistance || f.resumeFleeDistance >= f.loseDistance)
        ImGui::TextWrapped("逃走を繰り返すには、Stop range < Resume distance < Lose distance になるように設定してください。");
}

inline void Stats(CharacterData& c)
{
    ImGui::SliderInt("HP", &c.hp, 1, 500, "%d", clamp);
    ImGui::SetItemTooltip("最大 HP です。");
    if (c.role == CharacterRole::Companion || c.role == CharacterRole::Enemy)
    {
        ImGui::Checkbox("Despawn on death", &c.despawnOnDeath);
        ImGui::SetItemTooltip("OFF では死亡モーションの最後の姿勢で残ります。退場するまで同じ枠の敵は再出現しません。");
    }
    ImGui::SliderInt("Damage", &c.damage, 1, 100, "%d", clamp);
    ImGui::SetItemTooltip("攻撃が当たったときに与えるダメージです。");
    ImGui::Checkbox("Knockback", &c.knockback.enabled);
    ImGui::SetItemTooltip("攻撃が命中したときに相手を押し出します。");
    if (!c.knockback.enabled) return;
    ImGui::SliderFloat("Knockback distance", &c.knockback.distance, 0, 20, "%.2f", clamp);
    ImGui::SliderFloat("Knockback duration (s)", &c.knockback.duration, 0.01f, 5, "%.2f", clamp);
}

inline void Targeting(BehaviorData& b)
{
    auto& t = b.targeting;
    using namespace toy::kit;
    if (ImGui::BeginCombo("Target policy", TargetPolicyNames[static_cast<int>(t.policy)]))
    {
        for (auto value : {TargetPolicy::Nearest, TargetPolicy::LowestHp})
            if (ImGui::Selectable(TargetPolicyNames[static_cast<int>(value)], t.policy == value))
                t.policy = value;
        ImGui::EndCombo();
    }
    ImGui::SliderFloat("Switch cooldown (s)", &t.switchCooldownSec, 0, 10, "%.2f", clamp);
    ImGui::SetItemTooltip("反撃先を変更後、別の相手に切り替えない時間です。");
}

inline void Combat(BehaviorData& b)
{
    if (ImGui::BeginCombo("Combat Style", CombatStyleNames[static_cast<int>(b.style)]))
    {
        for (auto style : {CombatStyle::Aggressive, CombatStyle::Balanced, CombatStyle::Defensive, CombatStyle::Custom})
        {
            if (ImGui::Selectable(CombatStyleNames[static_cast<int>(style)], style == b.style))
                b.SetCombatStyle(style);
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("攻撃重視 / バランス / 生存重視 / 個別設定。攻撃範囲と移動速度は維持します。");
    ImGui::SliderFloat("Disengage", &b.disengageDistance, 1, 100, "%.1f", clamp);
    ImGui::SetItemTooltip("相手がこの距離以上離れると、戦闘をやめます。");
    if (b.disengageDistance <= b.personality.attackRange)
        ImGui::TextWrapped("戦闘をやめる距離（Disengage）が攻撃開始距離以下です。");
    ImGui::SeparatorText("Attack");
    ImGui::Checkbox("Approach on attack", &b.personality.approachOnAttack);
    ImGui::SetItemTooltip("攻撃時に相手へ踏み込みます。OFF では攻撃が届くまで歩いて近づきます。");
    if (b.personality.approachOnAttack)
    {
        ImGui::SliderFloat("Max approach", &b.personality.maxApproach, 0, 20, "%.2f", clamp);
        ImGui::SetItemTooltip("攻撃時に踏み込める最大距離です。すでに届く場合は踏み込みません。");
    }
    for (const auto& p : CombatParameters)
    {
        if (p.member == &CombatPersonality::retreatSpeed) ImGui::SeparatorText("Retreat and strafe");
        if (p.member == &CombatPersonality::retreatChance) ImGui::SeparatorText("After attack");
        if (!ParameterSlider(b.personality, p)) continue;
        b.style = b.GetCombatStyle();
    }
}

} // namespace character_designer::parameters
