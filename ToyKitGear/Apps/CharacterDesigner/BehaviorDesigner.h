#pragma once
#include "../Common/EventPanel.h"
#include "Project.h"
#include "PresetLibrary.h"
#include "KitCharacter/StateMachinePresets.h"
#include "ParametersPanel.h"
#include "StateGraphView.h"
#include "LuaEditor.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include <fstream>
#include "GearUI/EditorUI.h"

namespace character_designer {

// 無効状態でも理由を読めるようにする。
inline void BehaviorTip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
    {
        ImGui::SetTooltip("%s", text);
    }
}
inline constexpr auto StructureTip = "C++ 定義のため構造は固定です。状態・遷移・Agent は RegisterStates または Configure で変更します。";

// 新規キャラクターと既存キャラクターの両方で同じ選択肢とプレビューを使う。
inline const toy::kit::StateMachineOption* DefaultMachine(CharacterRole role)
{
    const std::string_view name = role == CharacterRole::Player ? "Player" :
                                  role == CharacterRole::Enemy ? "Enemy" :
                                  role == CharacterRole::Companion ? "Companion" : "Idle";
    for (const auto& option : toy::kit::StateMachinePresets())
    {
        if (option.Supports(role) && option.name == name)
        {
            return &option;
        }
    }
    throw std::logic_error("Missing default State Machine preset");
}

inline void MachinePicker(const CharacterDesc& actor, const toy::kit::StateMachineOption*& selected)
{
    if (!selected || !selected->Supports(actor.role))
    {
        selected = DefaultMachine(actor.role);
    }
    if (ImGui::BeginCombo("State Machine Preset", selected->name))
    {
        for (const auto& option : toy::kit::StateMachinePresets())
        {
            if (option.Supports(actor.role) && ImGui::Selectable(option.name, selected == &option))
            {
                selected = &option;
            }
        }
        ImGui::EndCombo();
    }
    const auto graph = selected->build("Preview");
    std::string states;
    for (const auto& row : graph.states)
    {
        if (!states.empty())
        {
            states += "  /  ";
        }
        if (row.id == graph.initial)
        {
            states += "* ";
        }
        states += row.id;
    }
    ImGui::TextWrapped("%s", states.c_str());
    ImGui::TextDisabled("* 初期状態    遷移 %d 件", int(graph.transitions.size()));
}

// The character and the definition have independent save boundaries. The test
// character is only a viewport choice and never enters the definition JSON.
class BehaviorDesigner
{
    toy::kit::gear::EventPanel eventPanel;
    rt::StateGraph draft;
    bool nativeSource = false;
    bool creating = false;
    const toy::kit::StateMachineOption* selectedPreset = nullptr;
    rt::StateGraph saved;
    std::string stateID, message, operationError;

    static void ErrorText(const std::string& text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, .52f, .42f, 1.f));
        ImGui::TextWrapped("%s", text.c_str());
        ImGui::PopStyleColor();
    }
    BehaviorDraft edits;
    std::string script, source;
    std::string copyName;
    LuaEditor editor;
    int selected = 0;
    bool editingAgent = false;
    std::string luaName, filter;
    PresetLibrary library;
    bool closeNewLua = false;
    std::size_t templateIndex = 0;
    BehaviorDraft::Spec newSpec;
    std::string parameterName;
    float parameterValue = 0;

    bool Changed() const { return !saved.id.empty() && draft != saved; }

    static void Choose(const char* label, std::string& value, const auto& items)
    {
        if (!ImGui::BeginCombo(label, value.c_str()))
        {
            return;
        }
        for (const auto& id : items)
        {
            if (ImGui::Selectable(id.c_str(), value == id))
            {
                value = id;
            }
        }
        ImGui::EndCombo();
    }

    enum class Mode { Inspector, Graph, Code };
    Mode mode = Mode::Inspector;
    bool renaming = false;
    bool showReference = false;
    bool resetScroll = false;
    float inspectorScroll = 0.f;
    bool CanEditCode(const rt::CharacterRegistry& registry) const
    {
        const auto& row = draft.states[selected];
        const auto it = registry.behaviors.find(row.behavior);
        return row.implementation == "Lua" && it != registry.behaviors.end() &&
               !it->second.preset && !it->second.script.empty();
    }

    void Switch(Mode next)
    {
        if (mode == next)
        {
            return;
        }
        fromNode.clear();
        mode = next;
        editingAgent = false;
        resetScroll = true;
        if (mode == Mode::Code)
        {
            kind = Kind::Lua;
        }
    }

    void Modes(const rt::CharacterRegistry& registry)
    {
        const bool editable = !editingAgent && CanEditCode(registry);
        if (!editable && mode == Mode::Code)
        {
            Switch(Mode::Inspector);
        }
        if (mode == Mode::Code)
        {
            const bool escape = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
                !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && editor.ExitRequested();
            if (ImGui::Button("Back") || escape)
            {
                Switch(Mode::Inspector);
            }
            ImGui::SameLine();
        }
        if (ImGui::RadioButton("Inspector", mode == Mode::Inspector))
        {
            Switch(Mode::Inspector);
        }
        BehaviorTip("ステートを選び、割り当てる Behavior とパラメーターを編集します。");
        ImGui::SameLine();
        if (ImGui::RadioButton("Graph", mode == Mode::Graph))
        {
            Switch(Mode::Graph);
        }
        BehaviorTip(nativeSource ? StructureTip : "状態を選択して遷移を追加・編集します。");
        ImGui::SameLine();
        ImGui::BeginDisabled(!editable);
        if (ImGui::RadioButton("Code", mode == Mode::Code))
        {
            Switch(Mode::Code);
        }
        ImGui::EndDisabled();
        if (!editable && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("編集可能な Lua を選択してください。標準 Lua は Convert to Lua で複製できます。");
        }
    }

    enum class Kind { Preset, Native, Lua };
    Kind kind = Kind::Preset;
    std::string browsing;
    std::string fromNode, linkCondition;
    rt::TransitionTrigger linkTrigger = rt::TransitionTrigger::Condition;
    void Graph(const rt::CharacterRegistry& registry, bool narrow, float footer)
    {
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = ImGui::GetContentRegionAvail().y - footer;
        if (ImGui::BeginChild("Overview", {narrow ? 0.f : width * .56f, narrow ? height * .5f : -footer},
                              ImGuiChildFlags_Borders))
        {
            const float canvas = std::max(100.f, ImGui::GetContentRegionAvail().y * .7f);
            const int clicked = DrawGraph(draft, draft.states[selected].id, {}, {}, canvas);
            if (clicked >= 0)
            {
                selected = clicked;
            }
        }
        ImGui::EndChild();
        if (!narrow)
        {
            ImGui::SameLine();
        }
        if (ImGui::BeginChild("Graph rules", {0, -footer}, ImGuiChildFlags_Borders))
        {
            ImGui::SeparatorText(draft.states[selected].id.c_str());
            if (!nativeSource)
            {
                Connect(registry);
            }
            else
            {
                ImGui::TextDisabled("C++  /  Graph は閲覧専用");
                BehaviorTip(StructureTip);
            }
            ImGui::SeparatorText("Transitions");
            Rules(registry);
        }
        ImGui::EndChild();
    }

    // Inspector と Graph で同じ条件の表現を編集する。
    void Trigger(std::string& name, rt::TransitionTrigger& trigger, const std::vector<std::string>& conditions)
    {
        bool event = trigger == rt::TransitionTrigger::Event;
        if (ImGui::Checkbox("Behavior event", &event))
        {
            trigger = event ? rt::TransitionTrigger::Event : rt::TransitionTrigger::Condition;
            name = event ? "" : conditions.front();
        }
        BehaviorTip("オンにすると、現在の Behavior が EmitSignal / emitSignal で通知した名前を次の Agent 判定で評価します。");
        if (!event)
        {
            Choose("Condition", name, conditions);
            return;
        }
        toy::kit::gear::PickEvent(eventPanel.Registry(),name);
        if (eventPanel.Registry().Find(name) && ImGui::SmallButton("Copy Lua emitSignal"))
        {
            ImGui::SetClipboardText(("ctx:emitSignal(\"" + name + "\")").c_str());
        }
    }

    void Connect(const rt::CharacterRegistry& registry)
    {
        if (registry.conditions.empty() || draft.states.size() < 2)
        {
            return;
        }
        if (fromNode.empty())
        {
            if (ImGui::Button("Connect from selected"))
            {
                fromNode = draft.states[selected].id;
            }
            return;
        }
        std::vector<std::string> conditions;
        for (const auto& [id, fn] : registry.conditions)
        {
            conditions.push_back(id);
        }
        if (linkTrigger == rt::TransitionTrigger::Condition && !registry.conditions.contains(linkCondition))
        {
            linkCondition = conditions.front();
        }
        ImGui::TextWrapped("%s からの遷移先ノードを選択", fromNode.c_str());
        Trigger(linkCondition, linkTrigger, conditions);
        ImGui::BeginDisabled(fromNode == draft.states[selected].id ||
            (linkTrigger == rt::TransitionTrigger::Event && !eventPanel.Registry().Find(linkCondition)));
        if (ImGui::Button("Connect"))
        {
            if (ConnectStates(draft, fromNode, draft.states[selected].id, linkCondition, linkTrigger))
            {
                fromNode.clear();
            }
            else
            {
                message = "同じ条件の遷移があります。Transitions で確認してください。";
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel link"))
        {
            fromNode.clear();
        }
    }

    // グラフ上の状態を選択し、状態名と対応する振る舞いの編集を下書きに反映する。
    void States(const CharacterDesc& actor)
    {
        if (actor.role == CharacterRole::Enemy || actor.role == CharacterRole::Companion)
        {
            if (ImGui::Selectable("Agent", editingAgent))
            {
                editingAgent = true;
            }
        }
        else
        {
            editingAgent = false;
        }
        ImGui::SeparatorText("States");
        ImGui::BeginDisabled(nativeSource || !fromNode.empty());
        bool prompt = false;
        if (ImGui::Button("+ Add state"))
        {
            renaming = false;
            stateID.clear();
            prompt = true;
        }
        BehaviorTip(nativeSource ? StructureTip : "状態を追加します。追加後に Behavior と遷移を設定してください。");
        ImGui::EndDisabled();
        int erase = -1;
        for (int i = 0; i < int(draft.states.size()); ++i)
        {
            const auto& id = draft.states[i].id;
            const auto label = (draft.initial == id ? "* " : "  ") + id;
            if (ImGui::Selectable(label.c_str(), !editingAgent && i == selected))
            {
                selected = i;
                editingAgent = false;
            }
            BehaviorTip(nativeSource ? "選択して Behavior とパラメーターを編集できます。初期状態・名前・削除は C++ 側で管理します。" :
                                       "選択して編集します。右クリックで初期状態の指定、名前変更、削除ができます。");
            if (ImGui::BeginPopupContextItem())
            {
                selected = i;
                editingAgent = false;
                ImGui::BeginDisabled(nativeSource || !fromNode.empty());
                if (ImGui::MenuItem("Set initial"))
                {
                    draft.initial = id;
                }
                if (nativeSource)
                {
                    BehaviorTip(StructureTip);
                }
                if (ImGui::MenuItem("Rename"))
                {
                    renaming = true;
                    stateID = id;
                    prompt = true;
                }
                if (nativeSource)
                {
                    BehaviorTip(StructureTip);
                }
                const bool referenced = id == draft.initial || std::ranges::any_of(draft.transitions,
                    [&](const auto& r) { return r.from == id || r.to == id; });
                if (ImGui::MenuItem("Delete", nullptr, false, !referenced))
                {
                    erase = i;
                }
                if (nativeSource)
                {
                    BehaviorTip(StructureTip);
                }
                if (!nativeSource && referenced && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                {
                    ImGui::SetTooltip("初期状態と遷移の参照を外してください。");
                }
                ImGui::EndDisabled();
                ImGui::EndPopup();
            }
        }
        if (erase >= 0)
        {
            draft.states.erase(draft.states.begin() + erase);
            selected = 0;
        }
        if (prompt)
        {
            ImGui::OpenPopup("State name");
        }
        if (ImGui::BeginPopupModal("State name", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::IsWindowAppearing())
            {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::InputText("State ID", &stateID);
            ImGui::BeginDisabled(!ValidId(stateID) || std::ranges::any_of(draft.states,
                [&](const auto& row) { return row.id == stateID; }));
            if (ImGui::Button(renaming ? "Rename" : "Add"))
            {
                if (renaming)
                {
                    auto& id = draft.states[selected].id;
                    if (draft.initial == id)
                    {
                        draft.initial = stateID;
                    }
                    for (auto& link : draft.transitions)
                    {
                        if (link.from == id)
                        {
                            link.from = stateID;
                        }
                        if (link.to == id)
                        {
                            link.to = stateID;
                        }
                    }
                    id = stateID;
                }
                else
                {
                    editingAgent = false;
                    selected = int(draft.states.size());
                    draft.states.push_back({stateID, "ToyKit.Idle", {}, {}});
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void Parameters(const rt::CharacterRegistry::BehaviorSpec& spec)
    {
        auto& values = draft.states[selected].parameters;
        const auto issue = spec.ParameterIssue(values);
        if (spec.parameterSchema == "ToyKit.Battle")
        {
            using namespace toy::kit::character;
            if (ImGui::BeginCombo("Combat Style", "Apply preset..."))
            {
                for (auto style : {CombatStyle::Aggressive, CombatStyle::Balanced, CombatStyle::Defensive})
                {
                    if (ImGui::Selectable(CombatStyleNames[static_cast<int>(style)]))
                    {
                        auto args = spec.Resolve(values);
                        CombatPersonality base;
                        for (auto& p : CombatParameters)
                        {
                            base.*p.member = args.at(p.key);
                        }
                        const auto preset = MakeCombatPersonality(style, base);
                        for (auto& p : CombatParameters)
                        {
                            if (base.*p.member != preset.*p.member)
                            {
                                values[p.key] = preset.*p.member;
                            }
                        }
                    }
                }
                ImGui::EndCombo();
            }
        }
        const auto resolved = spec.Resolve(values);
        const auto fieldRow = [&](const std::string& key, float initial) {
            const bool invalid = issue && issue->key == key;
            ImGui::PushID(key.c_str());
            const auto it = spec.fields.find(key);
            const rt::CharacterRegistry::Field fallback{key, "", 0.f, std::max(100.f, initial), .01f};
            const auto& field = it == spec.fields.end() ? fallback : it->second;
            float value = resolved.at(key);
            if (invalid)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, .52f, .42f, 1.f));
            }
            ImGui::Text("%s  %s", field.label.c_str(), field.unit.c_str());
            if (invalid)
            {
                ImGui::PopStyleColor();
            }
            if (spec.parameterSchema == "ToyKit.Battle" && key == "approachOnAttack")
            {
                bool enabled = value != 0;
                if (ImGui::Checkbox("##value", &enabled))
                {
                    values[key] = enabled ? 1.f : 0.f;
                }
            }
            else
            {
                ImGui::SetNextItemWidth(-80);
                if (ImGui::DragFloat("##value", &value, field.step, field.min, field.max, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                {
                    values[key] = value;
                }
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!values.contains(key));
            if (ImGui::SmallButton("Reset"))
            {
                values.erase(key);
            }
            BehaviorTip(values.contains(key) ? "この項目だけをパラメーター定義の既定値に戻します。" :
                                             "この項目は既に既定値を使っています。");
            ImGui::EndDisabled();
            if (invalid)
            {
                ErrorText(issue->message);
            }
            ImGui::PopID();
        };
        const bool follow = spec.parameterSchema == "ToyKit.Preset.FollowLeader";
        constexpr std::array order{"stopDistance", "followDistance", "returnDistance", "maxLeaderDistance"};
        if (follow)
        {
            ImGui::TextWrapped("停止 < 追従開始 <= 合流 < 離脱。離脱距離を超えると戦闘を中断し、合流距離まで戻ると索敵を再開します。");
            for (auto key : order)
            {
                if (spec.defaults.contains(key))
                {
                    fieldRow(key, spec.defaults.at(key));
                }
            }
        }
        for (const auto& [key, initial] : spec.defaults)
        {
            if (!follow || std::ranges::find(order, key) == order.end())
            {
                fieldRow(key, initial);
            }
        }
    }

    void StateParameters(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        auto& row = draft.states[selected];
        const auto label = [](const std::string& id) -> std::string {
            if (id.empty())
            {
                return "Auto  (Behavior)";
            }
            if (id == "ToyKit.Battle")
            {
                return "戦闘  /  Battle";
            }
            if (id == "ToyKit.Flee")
            {
                return "逃走  /  Flee";
            }
            if (id == "ToyKit.Preset.FollowLeader")
            {
                return "追従  /  FollowLeader";
            }
            if (id == "ToyKit.Preset.Wander")
            {
                return "徘徊  /  Wander";
            }
            if (id == "ToyKit.Idle")
            {
                return "待機  /  Idle";
            }
            return id;
        };
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##StateSchema", label(row.parameterSchema).c_str()))
        {
            const auto option = [&](const std::string& id) {
                if (!ImGui::Selectable(label(id).c_str(), id == row.parameterSchema) || id == row.parameterSchema)
                {
                    return;
                }
                row.parameterSchema = id;
                if (registry.behaviors.contains(row.behavior) || !id.empty())
                {
                    const auto& schema = registry.StateParameters(row);
                    std::erase_if(row.parameters, [&](const auto& pair) { return !schema.defaults.contains(pair.first); });
                }
            };
            option({});
            for (const auto& [id, schema] : registry.StandardSchemas())
            {
                option(id);
            }
            for (const auto& [id, spec] : registry.behaviors)
            {
                if (!spec.preset || spec.defaults.empty())
                {
                    continue;
                }
                if (id == "ToyKit.Preset.FollowLeader" && actor.role != CharacterRole::Companion)
                {
                    continue;
                }
                option(id);
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("定義を変更すると、共通する項目だけを引き継ぎます。");
        }
        if (registry.StandardSchemas().contains(row.parameterSchema))
        {
            auto schema = registry.StateParameters(row);
            if (auto it = registry.behaviors.find(row.behavior); it != registry.behaviors.end())
            {
                schema.defaults.insert(it->second.defaults.begin(), it->second.defaults.end());
                schema.fields.insert(it->second.fields.begin(), it->second.fields.end());
            }
            Parameters(schema);
            return;
        }
        const auto it = registry.behaviors.find(row.parameterSchema.empty() ? row.behavior : row.parameterSchema);
        if (it == registry.behaviors.end())
        {
            return;
        }
        if (row.parameterSchema.empty())
        {
            ImGui::TextDisabled("Auto は選択中の Behavior の定義を使います。");
        }
        else
        {
            ImGui::TextDisabled("Behavior を変更しても設定値を保持します。");
        }
        Parameters(it->second);
    }

    // 選択状態に割り当てた実装を調べ、その振る舞いで利用できる引数やアクションを編集する。
    void Inspector(const Project& project, const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        auto& row = draft.states[selected];
        ImGui::SeparatorText(row.id.c_str());
        if (ImGui::CollapsingHeader("State parameters", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::PushID(row.id.c_str());
            StateParameters(registry, actor);
            ImGui::PopID();
        }
        ImGui::SeparatorText("Behavior");
        auto current = registry.behaviors.find(row.behavior);
        const auto assigned = current != registry.behaviors.end() && current->second.preset ? Kind::Preset :
            row.implementation == "C++" ? Kind::Native : Kind::Lua;
        if (browsing != row.id)
        {
            browsing = row.id;
            kind = assigned;
            copyName.clear();
        }
        if (ImGui::RadioButton("Preset", kind == Kind::Preset))
        {
            kind = Kind::Preset;
        }
        BehaviorTip("ToyKit 標準の振る舞いを選び、設定値を調整します。");
        ImGui::SameLine();
        if (ImGui::RadioButton("C++", kind == Kind::Native))
        {
            kind = Kind::Native;
        }
        BehaviorTip("ゲーム側で登録した振る舞いを選びます。実装は C++ 側で変更します。");
        ImGui::SameLine();
        if (ImGui::RadioButton("Lua", kind == Kind::Lua))
        {
            kind = Kind::Lua;
        }
        BehaviorTip("Lua の振る舞いを選び、コードを編集できます。");
        if (kind != assigned)
        {
            ImGui::TextWrapped("候補を選ぶと %s を変更します。", row.behavior.c_str());
        }
        if (row.parameterSchema.empty() && !row.parameters.empty())
        {
            ImGui::TextDisabled("Auto では異なる定義を選ぶと設定値をリセットします。");
        }
        const bool presets = kind == Kind::Preset;
        if (presets)
        {
            ImGui::SetNextWindowSizeConstraints({ImGui::GetFontSize() * 26, 0}, {FLT_MAX, FLT_MAX});
        }
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##Behavior", kind == assigned ? row.behavior.c_str() : "Select Behavior"))
        {
            if (presets)
            {
                library.DrawFilters(registry);
                ImGui::BeginChild("Preset results", {0, ImGui::GetTextLineHeightWithSpacing() * 9});
            }
            bool found = false;
            for (const auto& [id, spec] : registry.behaviors)
            {
                if (presets ? !library.Matches(id, spec) :
                    kind == Kind::Native ? spec.preset || !(spec.create || spec.catalogOnly) : spec.preset || spec.script.empty())
                {
                    continue;
                }
                found = true;
                const bool active = assigned == kind && row.behavior == id;
                const auto reason = presets ? PresetLibrary::Unavailable(registry, spec, actor.role) : std::string{};
                const bool chosen = PresetLibrary::Choice(id, spec, active, reason);
                if (chosen && presets)
                {
                    ImGui::CloseCurrentPopup();
                }
                if (chosen && !active)
                {
                    auto next = id;
                    copyName.clear();
                    if (kind == Kind::Lua && !nativeSource && !edits.scripts.contains(id))
                    {
                        try
                        {
                            next = edits.Copy(project, edits.Name(project, actor.id + "_" + row.id), registry, id);
                        }
                        catch (const std::exception& e)
                        {
                            message = e.what();
                            continue;
                        }
                    }
                    row.behavior = next;
                    row.implementation = kind == Kind::Native || (spec.preset && spec.script.empty()) ? "C++" : "Lua";
                    if (row.parameterSchema.empty() && (current == registry.behaviors.end() ||
                        spec.parameterSchema.empty() || current->second.parameterSchema != spec.parameterSchema))
                    {
                        row.parameters.clear();
                    }
                    if (registry.StandardSchemas().contains(row.parameterSchema))
                    {
                        std::erase_if(row.parameters, [&](const auto& pair) {
                            return !registry.StateParameters(row).defaults.contains(pair.first) && !spec.defaults.contains(pair.first);
                        });
                    }
                    current = registry.behaviors.find(id);
                }
            }
            if (presets)
            {
                if (!found)
                {
                    ImGui::TextWrapped("該当する候補がありません。Clear で絞り込みを解除できます。");
                }
                ImGui::EndChild();
            }
            ImGui::EndCombo();
        }
        if (kind == Kind::Lua)
        {
            NewLua(project, registry, actor.role);
        }
        if (current == registry.behaviors.end() || current->first != row.behavior)
        {
            return;
        }
        const auto& spec = current->second;
        if (kind != (spec.preset ? Kind::Preset : row.implementation == "C++" ? Kind::Native : Kind::Lua))
        {
            return;
        }

        if (presets)
        {
            if (!spec.library.displayName.empty())
            {
                ImGui::TextUnformatted(spec.library.displayName.c_str());
            }
            PresetLibrary::Details(spec);
        }
        else if (!spec.description.empty())
        {
            ImGui::TextWrapped("%s", spec.description.c_str());
        }
        if (spec.catalogOnly && kind == Kind::Native)
        {
            ImGui::TextWrapped("ゲーム未リンク。設定のみ編集できます。");
        }
        if (spec.preset && spec.create && !spec.script.empty())
        {
            int implementation = row.implementation == "Lua" ? 0 : 1;
            if (ImGui::Combo("Implementation", &implementation, "Lua\0C++\0"))
            {
                row.implementation = implementation == 0 ? "Lua" : "C++";
            }
            BehaviorTip("パラメーターと Action を保持して、実行する言語を変更します。");
        }
        if (spec.preset && !spec.script.empty() && ImGui::CollapsingHeader("Preset options"))
        {
            if (copyName.empty() && ValidId(actor.id))
            {
                copyName = edits.Name(project, actor.id + "_" + row.id);
            }
            ImGui::InputText("Lua name", &copyName);
            ImGui::BeginDisabled(!ValidId(copyName));
            if (ImGui::Button("Convert to Lua"))
            {
                try
                {
                    row.behavior = edits.Copy(project, copyName, registry, row.behavior);
                    row.implementation = "Lua";
                    kind = Kind::Lua;
                    message = "下書きに複製しました。設定値は引き継がれます。";
                    copyName.clear();
                }
                catch (const std::exception& e)
                {
                    message = e.what();
                }
            }
            ImGui::EndDisabled();
            if (ImGui::TreeNode("View Lua source (read only)"))
            {
                std::ifstream file(registry.ScriptPath(spec));
                std::string line;
                while (std::getline(file, line))
                {
                    ImGui::TextUnformatted(line.c_str());
                }
                ImGui::TreePop();
            }
        }
        if (spec.parameterSchema == "ToyKit.Preset.Patrol" || row.behavior == "ToyKit.Patrol")
        {
            ImGui::TextWrapped("Preview では仮の2地点を使用します。実際の経路は Layout で設定します。");
        }
        if (kind == Kind::Lua)
        {
            if (ImGui::Button("Expand code"))
            {
                Switch(Mode::Code);
            }
            BehaviorTip("同じウィンドウで Lua の編集領域を広げます。Back で戻れます。");
            ImGui::SameLine();
            try
            {
                Code(project, registry, actor);
            }
            catch (const std::exception& e)
            {
                message = e.what();
            }
        }
    }

    void ResetNewLua()
    {
        luaName.clear();
        parameterName.clear();
        parameterValue = 0;
        newSpec = {};
        templateIndex = 0;
    }

    void NewLua(const Project& project, const rt::CharacterRegistry& registry, CharacterRole role)
    {
        if (closeNewLua)
        {
            ImGui::SetNextItemOpen(false);
            closeNewLua = false;
        }
        if (!ImGui::CollapsingHeader("New Lua Behavior"))
        {
            return;
        }
        ImGui::InputText("Name", &luaName);
        const auto& templates = LuaTemplates();
        if (ImGui::BeginCombo("Template", templates[templateIndex].name.c_str()))
        {
            for (std::size_t i = 0; i < templates.size(); ++i)
            {
                if (ImGui::Selectable(templates[i].name.c_str(), i == templateIndex) && i != templateIndex)
                {
                    templateIndex = i;
                    newSpec = {};
                    parameterName.clear();
                    parameterValue = 0;
                }
                BehaviorTip(templates[i].description.c_str());
            }
            ImGui::EndCombo();
        }
        if (!newSpec.draftSource)
        {
            try
            {
                newSpec = LoadLuaTemplate(project, templateIndex);
            }
            catch (const std::exception& e)
            {
                ErrorText(e.what());
                return;
            }
        }
        PresetLibrary::Details(newSpec);
        const auto reason = PresetLibrary::Unavailable(registry, newSpec, role);
        if (!reason.empty())
        {
            ErrorText(reason);
        }
        auto& newDefaults = newSpec.defaults;
        if (ImGui::TreeNode("Parameter defaults"))
        {
            for (const auto& param : templates[templateIndex].parameters)
            {
                const auto& f = param.field;
                ImGui::DragFloat(param.key.c_str(), &newDefaults.at(param.key), f.step, f.min, f.max,
                                 "%.2f", ImGuiSliderFlags_AlwaysClamp);
                BehaviorTip((f.label + " " + f.unit).c_str());
            }
            ImGui::InputText("Parameter", &parameterName);
            ImGui::DragFloat("Default", &parameterValue, .05f, 0.f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(newSpec.fields.contains(parameterName) || !ValidId(parameterName) ||
                                 !std::isfinite(parameterValue) || parameterValue < 0);
            if (ImGui::Button("Add / update"))
            {
                newDefaults[parameterName] = parameterValue;
            }
            ImGui::EndDisabled();
            for (auto it = newDefaults.begin(); it != newDefaults.end();)
            {
                if (newSpec.fields.contains(it->first))
                {
                    ++it;
                    continue;
                }
                ImGui::PushID(it->first.c_str());
                ImGui::Text("%s   %.2f", it->first.c_str(), it->second);
                ImGui::SameLine();
                if (toy::kit::gear::editor::DangerButton("Remove", {}, true))
                {
                    it = newDefaults.erase(it);
                }
                else
                {
                    ++it;
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        const auto id = project.game.filename().string() + "." + luaName;
        if (!luaName.empty() && !ValidId(luaName))
        {
            ErrorText("使用できない名前です。");
        }
        else if (registry.behaviors.contains(id))
        {
            ErrorText("同名の Behavior が登録済みです。");
        }
        ImGui::BeginDisabled(!reason.empty() || !ValidId(luaName) || registry.behaviors.contains(id));
        if (ImGui::Button("Create and assign to selected state"))
        {
            try
            {
                edits.Add(project, luaName, newSpec, *newSpec.draftSource);
            }
            catch (const std::exception& e)
            {
                message = e.what();
                ImGui::EndDisabled();
                return;
            }
            auto& row = draft.states[selected];
            row.behavior = id;
            row.implementation = "Lua";
            if (row.parameterSchema.empty())
            {
                row.parameters.clear();
            }
            else if (registry.StandardSchemas().contains(row.parameterSchema))
            {
                std::erase_if(row.parameters, [&](const auto& pair) {
                    return !registry.StateParameters(row).defaults.contains(pair.first) && !newDefaults.contains(pair.first);
                });
            }
            message = "下書き " + id;
            ResetNewLua();
            closeNewLua = true;
        }
        ImGui::EndDisabled();
        if (ImGui::Button("Cancel##NewLua"))
        {
            ResetNewLua();
            closeNewLua = true;
        }
    }

    void Reference(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        if (mode == Mode::Code)
        {
            if (ImGui::Button(showReference ? "Hide API Reference" : "API Reference"))
            {
                showReference = !showReference;
            }
            return;
        }
        if (ImGui::SmallButton("API Reference"))
        {
            ImGui::OpenPopup("State API");
        }
        if (!ImGui::BeginPopup("State API"))
        {
            return;
        }
        ReferenceContents(registry, actor);
        ImGui::EndPopup();
    }

    void ReferenceContents(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted("onEnter / onSuspend / onResume / onExit (ctx)");
        ImGui::TextUnformatted("onInput(ctx, input)   onTick(ctx, dt)");
        ImGui::TextWrapped("input:pressed(button)  押した瞬間 / input:down(button)  押している間");
        ImGui::TextUnformatted("ctx:elapsed()   ctx:param(key)   ctx:actions()   ctx:describe(id)");
        ImGui::TextUnformatted("ctx:getInt(key)   ctx:setInt(key, value)");
        ImGui::TextUnformatted("ctx:hasTarget()   ctx:distance()   ctx:canSee()   ctx:trait(key)");
        ImGui::TextUnformatted("ctx:offsetDistance([x, z])   ctx:targetHomeDistance()");
        if (ImGui::TreeNode("State parameters"))
        {
            const auto& row = draft.states[selected];
            if (registry.behaviors.contains(row.behavior) &&
                (row.parameterSchema.empty() || registry.StandardSchemas().contains(row.parameterSchema) || registry.behaviors.contains(row.parameterSchema)))
            {
                const auto args = registry.ResolveParameters(row);
                if (args.empty())
                {
                    ImGui::TextDisabled("No parameters");
                }
                for (const auto& [key, value] : args)
                {
                    ImGui::PushID(key.c_str());
                    const auto call = "ctx:param(\"" + key + "\")";
                    if (ImGui::SmallButton("Copy"))
                    {
                        ImGui::SetClipboardText(call.c_str());
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s = %.3f", call.c_str(), value);
                    ImGui::PopID();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Character traits"))
        {
            ImGui::TextUnformatted("hasPatrol (0/1)   healthRatio (nil without HP), meleeReach (Enemy / Companion)");
            ImGui::TextUnformatted("Companion: leaderDistance (-1 if absent)");
            ImGui::TreePop();
        }
        ImGui::TextUnformatted("ctx:emitSignal(\"Patrol.Provoked\", \"Target\")  発行時の標的の Agent へ");
        ImGui::TextUnformatted("ctx:emitSignal(\"Patrol.Alarm\", \"Broadcast\")  自分を含む同じシーンの全 Agent へ");
        ImGui::TextUnformatted("ctx:emitSignal(\"Patrol.BossDefeated\", \"Scene\")  所属シーンへ通知（本編のみ）");
        ImGui::TextUnformatted("ctx:emitSignal(\"Patrol.Arrived\")  次の Agent 判定にイベントを送る");
        ImGui::TextUnformatted("ctx:request(id [, input]) -> result, handle (継続時のみ)");
        ImGui::TextUnformatted("ctx:status(handle) -> status, elapsed, reason   ctx:cancel(handle) -> bool");
        ImGui::InputText("Search", &filter);
        auto current = registry.behaviors.find(draft.states[selected].behavior);
        for (const auto& [id, action] : registry.actions)
        {
            if (id.find(filter) == std::string::npos && action.description.find(filter) == std::string::npos)
            {
                continue;
            }
            const bool restricted = action.playerOnly && actor.role != CharacterRole::Player;
            const bool declared = current != registry.behaviors.end() &&
                std::ranges::find(current->second.requiredActions, id) != current->second.requiredActions.end();
            ImGui::PushID(id.c_str());
            ImGui::SeparatorText(id.c_str());
            ImGui::Text("%s   %s   %s", action.description.c_str(), restricted ? "Player 専用" : "",
                        declared ? "この State で使用" : "");
            ImGui::TextDisabled("%s   Priority %d", action.Ongoing() ? "Ongoing" : "Instant", action.policy.priority);
            for (const auto& channel : action.policy.channels)
            {
                ImGui::BulletText("%s", channel.c_str());
            }
            if (action.Ongoing())
            {
                ImGui::TextWrapped("%s / %s / %s", action.policy.interruptible ? "中断可" : "中断不可",
                                   action.policy.resumeOnPop ? "Pop で再開" : "Push で終了",
                                   action.policy.cancelOnDamage ? "被弾で中止" : "被弾時も継続");
            }
            if (!action.service.empty())
            {
                ImGui::TextDisabled("Requires %s", action.service.c_str());
            }
            std::string code = "ctx:request(\"" + id + "\"" + std::string(ActionArguments(action)) + ")";
            if (ImGui::SmallButton("Copy"))
            {
                ImGui::SetClipboardText(code.c_str());
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(code.c_str());
            ImGui::PopID();
        }
        ImGui::PopTextWrapPos();
    }

    void Rules(const rt::CharacterRegistry& registry)
    {
        if (nativeSource)
        {
            ImGui::TextDisabled("C++  /  遷移は閲覧専用");
            BehaviorTip(StructureTip);
            constexpr const char* operations[] = {"Change", "Push", "Pop", "Reset"};
            for (const auto& rule : draft.transitions)
            {
                if (rule.from != "*" && rule.from != draft.states[selected].id)
                {
                    continue;
                }
                ImGui::TextWrapped("%s%s  →  %s %s", rule.from == "*" ? "[All] " : "",
                    rule.name.c_str(), operations[int(rule.operation)], rule.to.c_str());
                BehaviorTip(StructureTip);
            }
            return;
        }
        std::vector<std::string> ids, conditions;
        for (const auto& s : draft.states)
        {
            ids.push_back(s.id);
        }
        auto sources = ids;
        sources.push_back("*");
        for (const auto& [id, fn] : registry.conditions)
        {
            conditions.push_back(id);
        }
        int previous = -1;
        ImGui::BeginDisabled(conditions.empty());
        if (ImGui::Button("Add transition"))
        {
            draft.transitions.push_back({draft.states[selected].id, ids[(selected+1)%ids.size()], conditions.front()});
        }
        ImGui::EndDisabled();
        for (int i = 0; i < int(draft.transitions.size()); ++i)
        {
            auto& r = draft.transitions[i];
            if (r.from != "*" && r.from != draft.states[selected].id)
            {
                continue;
            }
            ImGui::PushID(i);
            const int before = previous;
            previous = i;
            if (!ImGui::TreeNode("Rule", "%s%s  ->  %s", r.from == "*" ? "[All] " : "",
                                 r.name.c_str(), r.operation == rt::Operation::Pop ? "Pop" : r.to.c_str()))
            {
                ImGui::PopID();
                continue;
            }
            bool remove = toy::kit::gear::editor::DangerButton("Delete", {}, true);
            ImGui::SameLine();
            ImGui::BeginDisabled(before < 0);
            bool up = ImGui::SmallButton("Up");
            ImGui::EndDisabled();
            Choose("From", r.from, sources);
            Trigger(r.name, r.trigger, conditions);
            int op = int(r.operation);
            if (ImGui::Combo("Operation", &op, "Change\0Push\0Pop\0Reset\0"))
            {
                r.operation = rt::Operation(op);
                if (r.operation == rt::Operation::Pop)
                {
                    r.to.clear();
                }
                else if (r.to.empty())
                {
                    r.to = ids.front();
                }
            }
            if (r.operation != rt::Operation::Pop)
            {
                Choose("To", r.to, ids);
            }
            ImGui::TreePop();
            ImGui::PopID();
            if (remove)
            {
                draft.transitions.erase(draft.transitions.begin()+i);
                break;
            }
            if (up && before >= 0)
            {
                std::rotate(draft.transitions.begin() + before, draft.transitions.begin() + i,
                            draft.transitions.begin() + i + 1);
            }
        }
    }

    void Code(const Project& project, const rt::CharacterRegistry& registry, const CharacterDesc& character)
    {
        const auto& state = draft.states[selected];
        auto it = registry.behaviors.find(state.behavior);
        if (it == registry.behaviors.end() || state.implementation != "Lua" || it->second.preset)
        {
            return;
        }
        const auto& spec = it->second;
        if (script != state.behavior)
        {
            source = spec.draftSource ? *spec.draftSource : ReadScript(project.game, spec.script);
            script = state.behavior;
            editor.Open(source);
        }
        ImGui::TextWrapped("%s%s", spec.script.c_str(), spec.draftSource ? " *" : "");
        if (ImGui::Button("Check syntax"))
        {
            message = toy::kit::LuaEngine::CheckSyntax(source);
            if (message.empty())
            {
                message = "Syntax OK";
            }
        }
        if (ImGui::GetContentRegionAvail().x > 360.f)
        {
            ImGui::SameLine();
        }
        const auto before = source;
        const auto& usage = editor.Assist(source, registry, character);
        for (int line : usage.dynamicLines)
        {
            ImGui::TextWrapped("L%d  動的な Action の候補は -- @action ID で指定してください。", line);
        }
        if (!usage.ids.empty())
        {
            const auto issue = [&](const std::string& id) -> const char* {
                auto it = registry.actions.find(id);
                if (it == registry.actions.end())
                {
                    return "  未登録";
                }
                if (it->second.playerOnly && character.role != CharacterRole::Player)
                {
                    return "  Player 専用";
                }
                return "";
            };
            const bool missing = std::ranges::any_of(usage.ids, [&](const auto& id) { return *issue(id) != 0; });
            if (ImGui::TreeNode("Used actions", "Actions (%zu)%s", usage.ids.size(), missing ? "  /  要確認" : ""))
            {
                for (const auto& id : usage.ids)
                {
                    ImGui::BulletText("%s%s", id.c_str(), issue(id));
                }
                ImGui::TreePop();
            }
        }
        const float available = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing();
        editor.Draw(source, std::max(160.f, available));
        if (source != before)
        {
            edits.Edit(script, spec, before, source);
        }
    }

    void Save(const Project& project, BehaviorIndex& index, CharacterDesc& character,
              const std::filesystem::path& file, const std::optional<CharacterDesc>& baseline)
    {
        if (!file.empty() && toy::kit::character::ReadCharacter(file) != baseline)
        {
            throw std::runtime_error("キャラクターが外部で変更されています。再読込してください。");
        }
        edits.Save(project, character, draft, saved.id.empty() ? "" : rt::DefinitionJson(saved),
                   {}, file.parent_path(), file.empty() ? nullptr : &baseline.value(), nativeSource);
        index.Refresh(project);
        const auto previous = selected;
        const auto previousMode = mode;
        const bool wasAgent = editingAgent;
        Open(index.Effective(character), index.nativeOnly.contains(index.Id(character)));
        Switch(previousMode);
        editingAgent = wasAgent;
        selected = previous;
        message = "Saved";
        if (!index.characters.contains(character.id) || index.Id(index.characters.at(character.id)) != draft.id)
        {
            message += " / Character の Save で割り当てを保存してください。";
        }
    }

public:
    void EventDefinitions(const Project& project) { eventPanel.Draw(project.game); }
    void ReportError(const std::string& text) { operationError = text; }
    const BehaviorDraft& Edits() const { return edits; }
    bool Dirty() const { return creating || !edits.scripts.empty() || Changed(); }
    void Open(const rt::StateGraph& d, bool native = false)
    {
        nativeSource = native;
        creating = false;
        Switch(Mode::Inspector);
        editingAgent = false;
        inspectorScroll = 0.f;
        resetScroll = true;
        showReference = false;
        browsing.clear();
        draft = d;
        saved = d;
        selected = 0;
        fromNode.clear();
        ResetNewLua();
        closeNewLua = false;
        filter.clear();
        library = {};
        message.clear();
        operationError.clear();
        source.clear();
        edits = {};
        copyName.clear();
        script.clear();
    }
    void PreviewCode(const Project& project, const CharacterDesc& character)
    {
        if (!ImGui::CollapsingHeader("Edit Lua / selected state"))
        {
            return;
        }
        if (!message.empty())
        {
            ImGui::TextWrapped("%s", message.c_str());
        }
        try
        {
            auto registry = rt::CharacterRegistry::ForProject(project.game, character);
            edits.Apply(registry);
            Code(project, registry, character);
        }
        catch (const std::exception& e)
        {
            message = e.what();
        }
    }

    // 選択中のキャラクターに対して、状態グラフと各状態で使う振る舞いを同じ下書き上で編集する。
    void Draw(const Project& project, BehaviorIndex& index, CharacterDesc& character,
              bool* inlineVisible, auto&& preview, const std::filesystem::path& opened = {},
              const std::optional<CharacterDesc>& baseline = {}, std::function<void()> remember = {}, std::string validation = {})
    {
        const bool shared = !nativeSource && std::ranges::any_of(index.users[draft.id], [&](const auto& owner) { return owner != character.id; });
        EventDefinitions(project);
        ImGui::SameLine();
        if (inlineVisible)
        {
            if (ImGui::Button("Close"))
            {
                *inlineVisible = false;
            }
            ImGui::SameLine();
        }
        auto registry = rt::CharacterRegistry::ForProject(project.game, character);
        edits.Apply(registry);
        try
        {
            registry.Validate(character, draft);
            toy::kit::ValidateEventReferences(eventPanel.Registry(),draft);
        }
        catch (const std::exception& e)
        {
            validation = e.what();
        }
        ImGui::BeginDisabled(!validation.empty());
        const bool save = ImGui::Button(creating ? "Save & assign" : nativeSource ? "Save overrides" : "Save");
        BehaviorTip(!validation.empty() ? validation.c_str() : nativeSource ?
            "このキャラクターの Behavior とパラメーターの変更だけを KitGear/BehaviorOverrides に保存します。C++ 原本は変わりません。" :
            creating || shared ? "専用グラフを作成し、キャラクターの割り当ても保存します。" :
                                 "StateGraphs のグラフと使用中の Lua を保存します。");
        ImGui::EndDisabled();
        if (save)
        {
            const bool assignNew = creating;
            Save(project, index, character, (creating || shared) ? opened : std::filesystem::path{}, baseline);
            if (remember && !opened.empty() && (shared || assignNew))
            {
                remember();
            }
            return;
        }
        ImGui::SameLine();
        bool reload = ImGui::Button("Reload");
        BehaviorTip("未保存の変更を破棄し、保存済みの設定を再読込します。");
        if (reload && Dirty())
        {
            ImGui::OpenPopup("Discard changes?");
            reload = false;
        }
        if (ImGui::BeginPopupModal("Discard changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("行動定義と Lua の未保存変更を破棄しますか？");
            bool discard = ImGui::Button("Discard");
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || discard)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
            reload = discard;
        }
        if (reload)
        {
            index.Refresh(project);
            Open(index.Effective(character), index.nativeOnly.contains(index.Id(character)));
            return;
        }
        const auto blocked = registry.UnlinkedDependency(draft);
        ImGui::SameLine();
        ImGui::BeginDisabled(character.role == CharacterRole::None || !validation.empty() || !blocked.empty());
        bool play = ImGui::Button("Play");
        BehaviorTip(character.role == CharacterRole::None ? "動作テストには Role を選んでください。" :
            !validation.empty() ? validation.c_str() : !blocked.empty() ? blocked.c_str() :
            "保存前の Behavior と設定でキャラクターを再生します。");
        ImGui::EndDisabled();
        if (play)
        {
            auto actor = character;
            actor.stateGraph = draft.id;
            preview(actor, draft);
        }
        if (ImGui::GetContentRegionAvail().x > 220.f)
        {
            ImGui::SameLine();
        }
        Reference(registry, character);
        ImGui::SameLine();
        if (ImGui::Button("More"))
        {
            ImGui::OpenPopup("Options");
        }
        BehaviorTip(nativeSource ? "C++ 原本の設定に戻すには Reset overrides を選びます。" : "プリセットからの作成、グラフの複製を行います。");
        bool duplicate = false;
        bool restore = false;
        bool choose = false;
        if (ImGui::BeginPopup("Options"))
        {
            choose = ImGui::MenuItem("New from preset...", nullptr, false, !nativeSource && !opened.empty() && !Dirty());
            BehaviorTip(nativeSource ? StructureTip : Dirty() ? "先に保存または Reload してください。" : "プリセットから別のグラフを作成します。");
            if (nativeSource && registry.nativeGraphs.contains(draft.id))
            {
                restore = ImGui::MenuItem("Reset overrides", nullptr, false, !Dirty());
                BehaviorTip(Dirty() ? "先に保存または Reload してください。" :
                    "全ステートを C++ 原本に戻します。Save overrides を押すまで保存済みの差分は残ります。");
            }
            duplicate = ImGui::MenuItem("Duplicate graph...", nullptr, false, !nativeSource && !opened.empty() && validation.empty());
            BehaviorTip(nativeSource ? StructureTip : "現在のグラフを複製して割り当てます。");
            ImGui::EndPopup();
        }
        if (choose)
        {
            selectedPreset = DefaultMachine(character.role);
            ImGui::OpenPopup("New State Graph");
        }
        if (ImGui::BeginPopupModal("New State Graph", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            MachinePicker(character, selectedPreset);
            ImGui::TextUnformatted("新しい下書きを作成します。保存時に専用の JSON を作り、割り当てを変更します。");
            const bool create = ImGui::Button("Create draft");
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || create)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
            if (create)
            {
                // 保存までは元の ID で試行し、Reload で元のグラフに戻せるようにする。
                const auto baselineGraph = saved;
                Open(selectedPreset->build(draft.id), nativeSource);
                saved = baselineGraph;
                creating = true;
                return;
            }
        }
        if (restore)
        {
            // 基準は保存済みの差分を適用した状態のままにする。
            const auto baselineGraph = saved;
            Open(registry.nativeGraphs.at(draft.id), true);
            saved = baselineGraph;
            message = "C++ 原本を読み込みました。Save overrides で差分を解除します。";
            return;
        }
        if (creating)
        {
            ImGui::TextWrapped("新規グラフ  /  保存すると専用の JSON とキャラクター設定を保存します。");
        }
        else if (nativeSource)
        {
            ImGui::TextDisabled("C++  /  構造固定  ·  Behavior とパラメーターのみ編集可能");
        }
        if (duplicate)
        {
            ImGui::OpenPopup("Duplicate graph");
        }
        if (ImGui::BeginPopupModal("Duplicate graph", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("行動と Lua を複製して割り当て、キャラクター設定も保存します。");
            ImGui::BeginDisabled(!validation.empty());
            bool confirm = ImGui::Button("Duplicate & save");
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || confirm)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
            if (confirm)
            {
                Save(project, index, character, opened, baseline);
                if (remember)
                {
                    remember();
                }
                return;
            }
        }
        if (shared && !creating)
        {
            ImGui::TextWrapped("Save で専用の行動を作成し、キャラクター設定も保存します。");
        }
        if (!validation.empty())
        {
            ErrorText("保存・再生できません  " + validation);
        }
        if (!operationError.empty())
        {
            if (ImGui::SmallButton("Dismiss"))
            {
                operationError.clear();
            }
            else
            {
                ImGui::SameLine();
                ErrorText(operationError);
            }
        }
        std::string issue = blocked;
        for (const auto& [id, spec] : edits.scripts)
        {
            if (std::ranges::none_of(draft.states, [&](const auto& row) { return row.implementation == "Lua" && row.behavior == id; }))
            {
                issue += "  未使用のため保存対象外  " + id;
            }
        }
        Modes(registry);
        const float width = ImGui::GetContentRegionAvail().x;
        const float footer = ImGui::GetFrameHeightWithSpacing();
        const bool narrow = width < 510.f;
        if (mode == Mode::Graph)
        {
            Graph(registry, narrow, footer);
        }
        else
        {
            if (mode == Mode::Inspector)
            {
                if (ImGui::BeginChild("State list", {narrow ? 0.f : std::clamp(width * .31f, 180.f, 340.f),
                                                     narrow ? 145.f : -footer}, ImGuiChildFlags_Borders))
                {
                    States(character);
                }
                ImGui::EndChild();
                if (!narrow)
                {
                    ImGui::SameLine();
                }
            }
            // Keep the same child and input IDs when expanding the Lua editor.
            const bool reference = mode == Mode::Code && showReference;
            const bool side = reference && width >= 640.f;
            const float paneWidth = side ? width - std::clamp(width * .35f, 290.f, 470.f)
                                           - ImGui::GetStyle().ItemSpacing.x : 0.f;
            const float paneHeight = reference && !side ? ImGui::GetContentRegionAvail().y * .62f : -footer;
            if (resetScroll)
            {
                ImGui::SetNextWindowScroll({0.f, mode == Mode::Inspector ? inspectorScroll : 0.f});
                resetScroll = false;
            }
            if (ImGui::BeginChild("Behavior settings", {paneWidth, paneHeight}, ImGuiChildFlags_Borders))
            {
                if (mode == Mode::Code)
                {
                    ImGui::TextDisabled("%s / %s", character.id.c_str(), draft.states[selected].id.c_str());
                    ImGui::SameLine();
                    try
                    {
                        Code(project, registry, character);
                    }
                    catch (const std::exception& e)
                    {
                        ReportError(e.what());
                    }
                }
                else
                {
                    inspectorScroll = ImGui::GetScrollY();
                    if (editingAgent)
                    {
                        ImGui::BeginDisabled(nativeSource);
                        parameters::Targeting(draft.agent);
                        ImGui::EndDisabled();
                        if (nativeSource)
                        {
                            ImGui::TextDisabled("C++  /  Agent は閲覧専用");
                            BehaviorTip(StructureTip);
                        }
                        ImGui::TextWrapped("全ステートで共有します。戦闘を終了する距離は Battle の State parameters で調整します。");
                    }
                    else
                    {
                        Inspector(project, registry, character);
                        if (ImGui::CollapsingHeader("Transitions", ImGuiTreeNodeFlags_DefaultOpen))
                        {
                            Rules(registry);
                        }
                    }
                }
            }
            ImGui::EndChild();
            if (reference)
            {
                if (side)
                {
                    ImGui::SameLine();
                }
                if (ImGui::BeginChild("Code reference", {0, -footer}, ImGuiChildFlags_Borders))
                {
                    ReferenceContents(registry, character);
                }
                ImGui::EndChild();
            }
        }

        ImGui::Text("%s%s", character.id.c_str(), Dirty() ? " *" : "");
        ImGui::SameLine();
        const auto& status = !issue.empty() ? issue : !message.empty() ? message : registry.catalogStatus;
        if (status.empty() || (Dirty() && status == "Saved"))
        {
            ImGui::TextDisabled(Dirty() ? "Unsaved" : "Ready");
        }
        else
        {
            if (ImGui::SmallButton("Details"))
            {
                ImGui::OpenPopup("Status");
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(status.c_str());
            if (ImGui::BeginPopup("Status"))
            {
                ImGui::PushTextWrapPos(420);
                for (const auto* text : {&issue, &message, &registry.catalogStatus})
                {
                    if (!text->empty())
                    {
                        ImGui::TextUnformatted(text->c_str());
                    }
                }
                ImGui::PopTextWrapPos();
                ImGui::EndPopup();
            }
        }
    }
};
} // namespace character_designer
