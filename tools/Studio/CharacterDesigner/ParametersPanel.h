#pragma once

#include "KitCharacter/CharacterFile.h"
#include <algorithm>
#include <imgui.h>

namespace character_designer::parameters {

using namespace toy::kit::character;
inline constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;

// 編集画面とテスト中の切り替えで同じ選択肢を使う。
inline bool BehaviorControls(CharacterData& character)
{
    if (const auto& machine = character.behavior.machine)
    {
        ImGui::Text("State Machine   %s (%zu states)", machine->initial.c_str(), machine->states.size());
        return false;
    }
    auto& standard = character.behavior.standard;
    auto& routine = standard.routine;
    if (character.role != CharacterRole::NPC && character.role != CharacterRole::Enemy) return false;
    const bool npc = character.role == CharacterRole::NPC;
    bool changed = false;
    ImGui::SeparatorText("Standard Behavior");
    if (ImGui::BeginCombo("Routine", RoutineNames[static_cast<int>(routine)]))
    {
        for (auto value : {Routine::Idle, Routine::Wander, Routine::Flee, Routine::Chase, Routine::Lua})
        {
            if (!npc && (value == Routine::Chase || value == Routine::Lua)) continue;
            if (ImGui::Selectable(RoutineNames[static_cast<int>(value)], routine == value))
            {
                changed = routine != value;
                routine = value;
            }
        }
        ImGui::EndCombo();
    }
    if (npc) return changed;
    if (!character.hasCombat)
    {
        ImGui::TextWrapped("Combat stats がオフのため、戦闘開始条件は無効です。");
        return changed;
    }
    if (ImGui::BeginCombo("Start combat", TriggerNames[static_cast<int>(standard.trigger)]))
    {
        for (auto value : {CombatTrigger::None, CombatTrigger::OnSight, CombatTrigger::OnDamage})
            if (ImGui::Selectable(TriggerNames[static_cast<int>(value)], standard.trigger == value))
            {
                changed = changed || standard.trigger != value;
                standard.trigger = value;
            }
        ImGui::EndCombo();
    }
    if (standard.routine == Routine::Flee && standard.trigger == CombatTrigger::OnSight)
        ImGui::TextWrapped("OnSight では逃走より戦闘を優先します。ダメージを受けるまで逃げる場合は OnDamage を選びます。");
    return changed;
}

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

inline void Chase(BehaviorData& b, float sight)
{
    ImGui::SeparatorText("Chase");
    for (const auto& p : ChaseParameters) ParameterSlider(b.chase, p);
    const float limit = b.chase.loseDistance * b.chase.loseRangeMultiplier;
    ImGui::Text("Lose target at %.2f m", limit);
    if (b.chase.stopRange >= limit || b.chase.stopRange >= sight)
        ImGui::TextWrapped("Stop range は視界距離と追跡終了距離より小さくしてください。");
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

inline void RoutineParameters(CharacterData& c)
{
    auto& b = c.behavior;
    if (b.machine) return;
    const auto routine = b.standard.routine;
    // 逃走型の敵は警戒前に徘徊する。逃走型の NPC はその場で待つ。
    if (routine == Routine::Wander || (c.role == CharacterRole::Enemy && routine == Routine::Flee))
    {
        ImGui::SliderFloat("Wander radius", &b.wanderRadius, .01f, 25, "%.2f", clamp);
        ImGui::SetItemTooltip("出現地点を中心に歩き回る半径です。");
    }
    if (routine == Routine::Chase) Chase(b, c.sight);
    if (routine == Routine::Flee) Flee(b);
    if (routine == Routine::Idle && c.role == CharacterRole::NPC)
        ImGui::TextWrapped("その場で待機します。待機モーションは Animation の Idle で選びます。");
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

inline void ResetAI(CharacterData& c, const CharacterData& defaults)
{
    auto& b = c.behavior;
    if (ImGui::Button("Reset AI parameters"))
    {
        const auto standard = b.standard;
        b = defaults.behavior;
        c.companion = defaults.companion;
        b.standard = standard;
    }
    ImGui::SetItemTooltip("AI の数値を、キャラクターを開いた時点（モデルを選び直した場合はその直後）に戻します。\nRoutine、Start combat、HP、Damage は維持します。");
}

inline void Draw(CharacterData& c, const CharacterData& defaults, auto&& drawScript)
{
    const auto role = c.role;
    const bool npc = role == CharacterRole::NPC;
    const bool enemy = role == CharacterRole::Enemy;
    const bool companion = role == CharacterRole::Companion;
    ImGui::PushID(static_cast<int>(role));
    const float available = ImGui::GetContentRegionAvail().x;
    const float labelWidth = ImGui::CalcTextSize("Knockback duration (s)").x + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::PushItemWidth(std::clamp(available - labelWidth, available * .30f, available * .52f));
    ImGui::TextDisabled("Role   %s", RoleNames[static_cast<int>(role)]);

    if (role == CharacterRole::None)
        ImGui::TextWrapped("Character タブで Role を選ぶと、役割ごとの設定が表示されます。");
    else if (role == CharacterRole::Player)
    {
        Player(c);
        ImGui::SeparatorText("Behavior");
        drawScript();
    }
    else if (companion)
    {
        Companion(c);
        drawScript();
    }
    else
    {
        BehaviorControls(c);
        drawScript();
        RoutineParameters(c);
    }

    if (c.hasCombat)
    {
        const bool combatAI = companion || (enemy && (c.behavior.machine || c.behavior.standard.trigger != CombatTrigger::None));
        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Combat stats", npc ? 0 : ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (npc) ImGui::TextWrapped("標準の NPC では HP や攻撃設定を使いません。");
            Stats(c);
        }
        if ((enemy || companion) && ImGui::CollapsingHeader("Targeting"))
            Targeting(c.behavior);
        if (npc || enemy || companion)
        {
            ImGui::PushID(combatAI ? "active" : "inactive");
            if (ImGui::CollapsingHeader("Combat", combatAI ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                if (npc) ImGui::TextWrapped("独自の戦闘 AI 用の設定です。標準の NPC は戦闘に入りません。");
                if (enemy && !combatAI) ImGui::TextWrapped("Start combat が None のため、戦闘は開始しません。");
                Combat(c.behavior);
            }
            ImGui::PopID();
        }
    }
    if ((enemy || companion || npc) && !c.behavior.machine && !defaults.behavior.machine)
    {
        ImGui::Spacing();
        ResetAI(c, defaults);
    }
    ImGui::PopItemWidth();
    ImGui::PopID();
}

} // namespace character_designer::parameters
