#pragma once

#include "ParametersPanel.h"
#include "KitCharacter/NPCRegistry.h"
#include <imgui_stdlib.h>
#include <cmath>

namespace character_designer::states {
using namespace toy::kit::character;

// 数値の上書きと、状態・遷移の配置や参照ファイルの変更を分ける。
inline bool SameStructure(const BehaviorData& a, const BehaviorData& b)
{
    if (!a.machine || !b.machine)
        return !a.machine && !b.machine && a.standard.routine == b.standard.routine &&
               a.standard.trigger == b.standard.trigger && a.script == b.script;
    return a.machine->initial == b.machine->initial &&
        std::ranges::equal(a.machine->states, b.machine->states, [](const auto& x, const auto& y) {
            return x.id == y.id && x.behavior == y.behavior && x.script == y.script;
        }) &&
        std::ranges::equal(a.machine->transitions, b.machine->transitions, [](const auto& x, const auto& y) {
            return x.from == y.from && x.to == y.to && x.condition == y.condition;
        });
}

inline bool Convert(BehaviorData& b, bool player = false)
{
    if (b.machine || b.standard.trigger != CombatTrigger::None) return false;
    if (player)
    {
        if (b.standard.routine != Routine::Idle) return false;
        b.machine = StateMachineData{"Field", {{"Field", "ToyKit.Player", {}, {}}}, {}};
        return true;
    }
    BehaviorStateData state{"Default", std::string("ToyKit.") + RoutineNames[static_cast<int>(b.standard.routine)], {}, {}};
    if (b.standard.routine == Routine::Lua)
    {
        state.script = b.script;
        state.parameters = b.scriptParameters;
    }
    b.machine = StateMachineData{state.id, {state}, {}};
    return true;
}

inline std::optional<Routine> Single(const StateMachineData& m, bool player = false)
{
    if (m.states.size() != 1 || !m.transitions.empty()) return {};
    const auto& s = m.states.front();
    if (player)
    {
        if (s.behavior == "ToyKit.Player" && s.parameters.empty()) return Routine::Idle;
        return {};
    }
    for (auto r : {Routine::Idle, Routine::Wander, Routine::Chase, Routine::Flee, Routine::Lua})
        if (s.behavior == std::string("ToyKit.") + RoutineNames[static_cast<int>(r)] &&
            (r == Routine::Lua || s.parameters.empty())) return r;
    return {};
}

inline bool Contains(const StateMachineData& m, const std::string& id)
{
    return std::ranges::any_of(m.states, [&](const auto& s) { return s.id == id; });
}

// 参照の付け替えで自己遷移が発生する場合は、遷移を先に編集してもらう。
inline bool Replace(StateMachineData& m, size_t index, std::string id, bool remove)
{
    const auto old = m.states.at(index).id;
    if (remove)
    {
        if (m.states.size() == 1 || old == id || (!id.empty() && !Contains(m, id))) return false;
        if (m.initial == old && id.empty()) return false;
        for (const auto& t : m.transitions)
            if ((t.from == old || t.to == old) && (id.empty() || t.from == id || t.to == id)) return false;
    }
    else if (!ValidId(id) || Contains(m, id)) return false;
    if (m.initial == old) m.initial = id;
    for (auto& t : m.transitions)
    {
        if (t.from == old) t.from = id;
        if (t.to == old) t.to = id;
    }
    if (remove) m.states.erase(m.states.begin() + index);
    else m.states[index].id = id;
    return true;
}

inline void Add(StateMachineData& m, BehaviorStateData state)
{
    for (int i = 1; Contains(m, state.id); ++i) state.id = "State" + std::to_string(i);
    m.states.push_back(std::move(state));
}

inline void Arguments(BehaviorArgs& values, const std::map<std::string, ArgumentSpec>& specs)
{
    for (const auto& [key, spec] : specs)
    {
        ImGui::PushID(key.c_str());
        bool enabled = values.contains(key);
        if (!spec.required)
        {
            if (ImGui::Checkbox("##override", &enabled) && !enabled) values.erase(key);
            ImGui::SameLine();
        }
        float value = values.contains(key) ? values.at(key) : std::clamp(1.f, spec.min, spec.max);
        ImGui::BeginDisabled(!enabled && !spec.required);
        if (ImGui::InputFloat(key.c_str(), &value, 0, 0, "%.7g") && std::isfinite(value))
            values[key] = std::clamp(value, spec.min, spec.max);
        ImGui::EndDisabled();
        if (enabled && !values.contains(key)) values[key] = value;
        if (!enabled && spec.required) ImGui::TextDisabled("Required");
        ImGui::PopID();
    }
}

inline void Required(BehaviorArgs& values, const std::map<std::string, ArgumentSpec>& specs)
{
    values.clear();
    for (const auto& [key, spec] : specs)
        if (spec.required) values[key] = std::clamp(1.f, spec.min, spec.max);
}

inline void Pick(const char* label, const StateMachineData& m, std::string& id,
                 const std::string& exclude = {}, bool global = false)
{
    if (!ImGui::BeginCombo(label, id.empty() ? "None" : id.c_str())) return;
    if (global && ImGui::Selectable("* (All)", id == "*")) id = "*";
    for (const auto& s : m.states)
        if (s.id != exclude && ImGui::Selectable(s.id.c_str(), id == s.id)) id = s.id;
    ImGui::EndCombo();
}

inline void Rules(StateMachineData& m, size_t selected, const ConditionRegistry& registry)
{
    ImGui::SeparatorText("Transitions");
    ImGui::TextWrapped("必須 → 共通 (*) → 状態別。各グループ内は上から順に判定します。");
    auto& rows = m.transitions;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));
        auto& t = rows[i];
        const auto& entries = registry.Entries();
        const auto title = std::to_string(i + 1) + ". " + t.from + " -> " + t.to + "  " + t.condition + "###rule";
        if (ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto spec = entries.find(t.condition);
            const bool required = spec != entries.end() && spec->second.required;
            ImGui::TextDisabled("%s", required ? "Required" : t.from == "*" ? "Global" : "Local");
            ImGui::BeginDisabled(required);
            Pick("From", m, t.from, t.to, true);
            ImGui::EndDisabled();
            Pick("To", m, t.to, t.from);
            if (ImGui::BeginCombo("Condition", t.condition.c_str()))
            {
                for (const auto& [key, def] : entries)
                    if (ImGui::Selectable(key.c_str(), t.condition == key) && t.condition != key)
                    {
                        t.condition = key;
                        if (def.required) t.from = "*";
                        Required(t.args, def.args);
                    }
                ImGui::EndCombo();
            }
            if (auto it = entries.find(t.condition); it != entries.end())
            {
                ImGui::TextWrapped("%s", it->second.description.c_str());
                Arguments(t.args, it->second.args);
            }
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("Up")) std::swap(rows[i], rows[i - 1]);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == rows.size());
            if (ImGui::SmallButton("Down")) std::swap(rows[i], rows[i + 1]);
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove"))
            {
                rows.erase(rows.begin() + i);
                ImGui::PopID();
                break;
            }
        }
        ImGui::PopID();
    }
    if (ImGui::Button("Add transition"))
    {
        const auto& to = m.states[(selected + 1) % m.states.size()];
        rows.push_back({m.states.size() > 1 ? m.states[selected].id : "*", to.id,
                        registry.Entries().contains("ToyKit.HasTarget") ? "ToyKit.HasTarget" : "ToyKit.TargetLocked", {}});
    }
}

struct Panel
{
    size_t selected = 0;
    std::string name, replacement;

    void Draw(CharacterData& c, const std::filesystem::path& assets, auto&& script)
    {
        const bool player = c.role == CharacterRole::Player;
        const bool fighter = c.role == CharacterRole::Enemy || c.role == CharacterRole::Companion;
        auto& b = c.behavior;
        if (!b.machine && fighter)
        {
            const bool canConvert = c.hasCombat && b.standard.trigger == CombatTrigger::OnSight &&
                (c.role == CharacterRole::Companion || b.standard.routine == Routine::Wander);
            ImGui::BeginDisabled(!canConvert);
            if (ImGui::Button("Convert to State Machine...")) ImGui::OpenPopup("Convert fighter");
            ImGui::EndDisabled();
            if (!canConvert) ImGui::TextWrapped("戦闘設定を有効にした Wander / OnSight の敵と、追従する味方を変換できます。");
            if (ImGui::BeginPopup("Convert fighter"))
            {
                ImGui::TextWrapped(c.role == CharacterRole::Enemy ? "巡回・戦闘・帰還・死亡に分けます。" : "追従・戦闘・死亡に分けます。");
                if (ImGui::Button("Convert to v10"))
                {
                    b.machine = FighterMachine(c.role);
                    selected = 0;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            return;
        }
        if (!b.machine)
        {
            ImGui::TextDisabled("Single (v9)");
            const bool incompatible = player && b.standard.routine != Routine::Idle;
            if (incompatible) ImGui::TextWrapped("単一行動を Idle に戻してから変換してください。");
            ImGui::BeginDisabled(b.standard.trigger != CombatTrigger::None || incompatible);
            if (ImGui::Button("Convert to State Machine...")) ImGui::OpenPopup("Convert");
            ImGui::EndDisabled();
            if (b.standard.trigger != CombatTrigger::None)
            {
                ImGui::TextWrapped("戦闘開始条件のある設定は変換できません。");
                if (ImGui::SmallButton("Clear combat trigger")) b.standard.trigger = CombatTrigger::None;
            }
            if (ImGui::BeginPopup("Convert"))
            {
                ImGui::TextUnformatted(player ? "Player の入力を Field に移します。旧版では開けません。" : "現在の行動を Default に移します。\n保存後は旧版の Studio で開けません。");
                if (ImGui::Button("Convert to v10"))
                {
                    Convert(b, player);
                    selected = 0;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            return;
        }
        auto& m = *b.machine;
        const auto preset = fighter ? FighterMachine(c.role) : StateMachineData{};
        const bool standard = fighter && preset.initial == m.initial &&
            std::ranges::equal(preset.states, m.states, [](const auto& a, const auto& b) {
                return a.id == b.id && a.behavior == b.behavior && b.parameters.empty() && b.script.empty();
            }) && std::ranges::equal(preset.transitions, m.transitions, [](const auto& a, const auto& b) {
                return a.from == b.from && a.to == b.to && a.condition == b.condition && b.args.empty();
            });
        const auto single = standard ? std::optional{c.role == CharacterRole::Enemy ? Routine::Wander : Routine::Idle}
                                     : Single(m, player);
        ImGui::BeginDisabled(!single);
        if (ImGui::Button("Return to Single (v9)"))
        {
            b.standard.routine = *single;
            if (fighter) b.standard.trigger = CombatTrigger::OnSight;
            b.script = m.states.front().script;
            b.scriptParameters = m.states.front().parameters;
            b.machine.reset();
            ImGui::EndDisabled();
            return;
        }
        ImGui::EndDisabled();
        if (!single && fighter) ImGui::TextWrapped("標準構成だけ v9 に戻せます。");
        if (!single && !fighter) ImGui::TextWrapped("遷移がなく、単一行動で表現できる 1 状態だけ v9 に戻せます。");
        const auto& registry = CharacterStateRegistry::ForAssets(assets, c.role);
        ImGui::SeparatorText("States");
        Pick("Initial", m, m.initial);
        if (selected >= m.states.size()) selected = 0;
        if (ImGui::BeginCombo("Editing", m.states[selected].id.c_str()))
        {
            for (size_t i = 0; i < m.states.size(); ++i)
                if (ImGui::Selectable(m.states[i].id.c_str(), selected == i)) selected = i;
            ImGui::EndCombo();
        }
        const bool add = ImGui::SmallButton("Add");
        ImGui::SameLine();
        if (ImGui::SmallButton("Duplicate") || add)
        {
            Add(m, add ? BehaviorStateData{"State", player || fighter ? "ToyKit.Inactive" : "ToyKit.Idle", {}, {}} : m.states[selected]);
            selected = m.states.size() - 1;
        }
        if (ImGui::SmallButton("Rename"))
        {
            name = m.states[selected].id;
            ImGui::OpenPopup("Rename state");
        }
        if (ImGui::BeginPopup("Rename state"))
        {
            ImGui::SetNextItemWidth(180);
            ImGui::InputText("ID", &name);
            ImGui::BeginDisabled(!ValidId(name) || Contains(m, name));
            if (ImGui::Button("Apply") && Replace(m, selected, name, false)) ImGui::CloseCurrentPopup();
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(m.states.size() == 1);
        if (ImGui::SmallButton("Delete"))
        {
            replacement.clear();
            ImGui::OpenPopup("Delete state");
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("Delete state"))
        {
            ImGui::SetNextItemWidth(160);
            Pick("Replace with", m, replacement, m.states[selected].id);
            auto copy = m;
            const bool valid = Replace(copy, selected, replacement, true);
            if (!valid) ImGui::TextWrapped("参照の置換先を選んでください。自己遷移になる行は先に変更してください。");
            ImGui::BeginDisabled(!valid);
            if (ImGui::Button("Delete state"))
            {
                m = std::move(copy);
                selected = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        auto& s = m.states[selected];
        ImGui::PushID(s.id.c_str());
        const auto& entries = registry.behaviors.Entries();
        if (ImGui::BeginCombo("Behavior", s.behavior.c_str()))
        {
            for (const auto& [key, spec] : entries)
                if (ImGui::Selectable(key.c_str(), key == s.behavior) && key != s.behavior)
                {
                    s.behavior = key;
                    s.script.clear();
                    Required(s.parameters, spec.parameters);
                }
            ImGui::EndCombo();
        }
        if (auto it = entries.find(s.behavior); it != entries.end())
        {
            ImGui::TextWrapped("%s", it->second.description.c_str());
            if (s.behavior == "ToyKit.Lua")
            {
                if (!s.script.empty())
                    for (const auto& other : m.states)
                        if (other.id != s.id && other.script == s.script)
                            ImGui::TextWrapped("同じファイルを使用中  %s", other.id.c_str());
                script(s);
            }
            else
            {
                Arguments(s.parameters, it->second.parameters);
                if (s.behavior == "ToyKit.Patrol")
                    ImGui::SliderFloat("Wander radius", &b.wanderRadius, .01f, 25, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (s.behavior == "ToyKit.Flee" || s.behavior == "ToyKit.Chase")
                {
                    ImGui::TextDisabled("Shared settings");
                    if (s.behavior == "ToyKit.Flee") parameters::Flee(b);
                    else parameters::Chase(b, c.sight);
                }
            }
        }
        ImGui::PopID();
        Rules(m, selected, registry.conditions);
        try
        {
            for (const auto& warning : ValidateCharacterStates(c, assets, registry))
                ImGui::TextWrapped("%s", warning.c_str());
        }
        catch (const std::exception& e) { ImGui::TextWrapped("%s", e.what()); }
    }
};
} // namespace character_designer::states
