#pragma once
#include "GearUI/Theme.h"
#include "../Common/EventPanel.h"
#include "Project.h"
#include "PresetLibrary.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "ParametersPanel.h"
#include "StateGraphView.h"
#include "BehaviorLua.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include "GearUI/EditorUI.h"

namespace character_designer {
using toy::kit::gear::Label;

// 無効状態でも理由を読めるようにする。
inline void BehaviorTip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
    {
        ImGui::SetTooltip("%s", text);
    }
}
inline constexpr auto StructureTip = "C++ defines this structure. Edit states, transitions and agents in RegisterStates or Configure.";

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
    if (ImGui::BeginCombo(Label("State Machine Preset"), selected->name))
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
    ImGui::TextDisabled(Tr("* Initial state    %d transitions"), int(graph.transitions.size()));
}

// The character and the definition have independent save boundaries. The test
// character is only a viewport choice and never enters the definition JSON.
class BehaviorDesigner
{
    toy::kit::gear::EventPanel eventPanel;
    rt::StateGraph draft;
    bool nativeSource{};
    bool creating{};
    const toy::kit::StateMachineOption* selectedPreset{};
    rt::StateGraph saved;
    std::string stateID, message, operationError;

    static void ErrorText(const std::string& text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::Error());
        ImGui::TextWrapped("%s", text.c_str());
        ImGui::PopStyleColor();
    }
    BehaviorDraft edits;
    // フレームごとに作る Resolver も、同じ編集対象の間は定義を共有する。
    std::shared_ptr<rt::CharacterDefinitions> definitions{std::make_shared<rt::CharacterDefinitions>()};
    std::string script, source;
    std::string copyName;
    BehaviorLua editor;
    int selected{};
    bool editingAgent{};
    std::string luaName, filter;
    PresetLibrary library;
    bool closeNewLua{};
    std::size_t templateIndex{};
    BehaviorDraft::Spec newSpec;
    std::string parameterName;
    float parameterValue{};

    bool Changed() const { return !saved.id.empty() && draft != saved; }

    static void Choose(const char* label, std::string& value, const auto& items)
    {
        if (!ImGui::BeginCombo(Label(label), value.c_str()))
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
    Mode mode{Mode::Inspector};
    bool renaming{};
    bool showReference{};
    bool resetScroll{};
    float inspectorScroll{};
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
            if (ImGui::Button(Label("Back")) || escape)
            {
                Switch(Mode::Inspector);
            }
            ImGui::SameLine();
        }
        if (ImGui::RadioButton(Label("Inspector"), mode == Mode::Inspector))
        {
            Switch(Mode::Inspector);
        }
        BehaviorTip(Tr("Select a state to edit its behavior and parameters."));
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Graph"), mode == Mode::Graph))
        {
            Switch(Mode::Graph);
        }
        BehaviorTip(nativeSource ? Tr(StructureTip) : Tr("Select a state to add or edit transitions."));
        ImGui::SameLine();
        ImGui::BeginDisabled(!editable);
        if (ImGui::RadioButton(Label("Code"), mode == Mode::Code))
        {
            Switch(Mode::Code);
        }
        ImGui::EndDisabled();
        if (!editable && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("%s", Tr("Select editable Lua. Use Convert to Lua to copy a built-in script."));
        }
    }

    enum class Kind { Preset, Native, Lua };
    Kind kind{Kind::Preset};
    std::string browsing;
    std::string fromNode, linkCondition;
    rt::TransitionTrigger linkTrigger{rt::TransitionTrigger::Condition};
    void Graph(const CharacterDesc& actor, const rt::CharacterRegistry& registry, bool narrow, float footer)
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
                Connect(actor, registry);
            }
            else
            {
                ImGui::TextDisabled("%s", Tr("C++  /  Read-only graph"));
                BehaviorTip(Tr(StructureTip));
            }
            ImGui::SeparatorText(Tr("Transitions"));
            Rules(actor, registry);
        }
        ImGui::EndChild();
    }

    // Inspector と Graph で同じ条件の表現を編集する。
    void Trigger(const CharacterDesc& actor, std::string& name, rt::TransitionTrigger& trigger, const std::vector<std::string>& conditions)
    {
        bool event = trigger == rt::TransitionTrigger::Event;
        if (ImGui::Checkbox(Label("Behavior event"), &event))
        {
            trigger = event ? rt::TransitionTrigger::Event : rt::TransitionTrigger::Condition;
            name = event ? "" : conditions.front();
        }
        BehaviorTip(Tr("Evaluate signals emitted by the current behavior on the next agent update."));
        if (!event)
        {
            Choose("Condition", name, conditions);
            return;
        }
        toy::kit::gear::PickEvent(eventPanel.Registry(),name);
        const auto* desc = eventPanel.Registry().Find(name);
        if (desc && desc->defaultScope == toy::kit::EventScope::Scene)
        {
            const auto subscribed = std::ranges::any_of(actor.sceneSlots, [&](const auto& slot) {
                return slot.when.event == name;
            });
            ImGui::TextWrapped("%s", subscribed ? Tr("Subscribed in Character Designer.") :
                Tr("To receive this scene event, add a slot under Attributes."));
        }
        if (desc && ImGui::SmallButton(Label("Copy Lua emitSignal")))
        {
            ImGui::SetClipboardText(("ctx:emitSignal(\"" + name + "\")").c_str());
        }
    }

    void Connect(const CharacterDesc& actor, const rt::CharacterRegistry& registry)
    {
        if (registry.conditions.empty() || draft.states.size() < 2)
        {
            return;
        }
        if (fromNode.empty())
        {
            if (ImGui::Button(Label("Connect from selected")))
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
        ImGui::TextWrapped(Tr("Select a destination node from %s"), fromNode.c_str());
        Trigger(actor, linkCondition, linkTrigger, conditions);
        ImGui::BeginDisabled(fromNode == draft.states[selected].id ||
            (linkTrigger == rt::TransitionTrigger::Event && !eventPanel.Registry().Find(linkCondition)));
        if (ImGui::Button(Label("Connect")))
        {
            if (ConnectStates(draft, fromNode, draft.states[selected].id, linkCondition, linkTrigger))
            {
                fromNode.clear();
            }
            else
            {
                message = Tr("This transition already exists. Check Transitions.");
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel link")))
        {
            fromNode.clear();
        }
    }

    // グラフ上の状態を選択し、状態名と対応する振る舞いの編集を下書きに反映する。
    void States(const CharacterDesc& actor)
    {
        if (actor.role == CharacterRole::Enemy || actor.role == CharacterRole::Companion)
        {
            if (ImGui::Selectable(Label("Agent"), editingAgent))
            {
                editingAgent = true;
            }
        }
        else
        {
            editingAgent = false;
        }
        ImGui::SeparatorText(Tr("States"));
        ImGui::BeginDisabled(nativeSource || !fromNode.empty());
        bool prompt = false;
        if (ImGui::Button(Label("+ Add state")))
        {
            renaming = false;
            stateID.clear();
            prompt = true;
        }
        BehaviorTip(nativeSource ? Tr(StructureTip) : Tr("Add a state, then configure its behavior and transitions."));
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
            BehaviorTip(nativeSource ? Tr("Select to edit behavior and parameters. C++ manages initial state, names and deletion.") :
                                       Tr("Select to edit. Right-click to set the initial state, rename or delete."));
            if (ImGui::BeginPopupContextItem())
            {
                selected = i;
                editingAgent = false;
                ImGui::BeginDisabled(nativeSource || !fromNode.empty());
                if (ImGui::MenuItem(Label("Set initial")))
                {
                    draft.initial = id;
                }
                if (nativeSource)
                {
                    BehaviorTip(Tr(StructureTip));
                }
                if (ImGui::MenuItem(Label("Rename")))
                {
                    renaming = true;
                    stateID = id;
                    prompt = true;
                }
                if (nativeSource)
                {
                    BehaviorTip(Tr(StructureTip));
                }
                const bool referenced = id == draft.initial || std::ranges::any_of(draft.transitions,
                    [&](const auto& r) { return r.from == id || r.to == id; });
                if (ImGui::MenuItem(Label("Delete"), nullptr, false, !referenced))
                {
                    erase = i;
                }
                if (nativeSource)
                {
                    BehaviorTip(Tr(StructureTip));
                }
                if (!nativeSource && referenced && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                {
                    ImGui::SetTooltip("%s", Tr("Remove initial state and transition references first."));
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
            ImGui::OpenPopup(Label("State name"));
        }
        if (ImGui::BeginPopupModal(Label("State name"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::IsWindowAppearing())
            {
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::InputText(Label("State ID"), &stateID);
            ImGui::BeginDisabled(!ValidId(stateID) || std::ranges::any_of(draft.states,
                [&](const auto& row) { return row.id == stateID; }));
            if (ImGui::Button(renaming ? Label("Rename") : Label("Add")))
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
            if (ImGui::Button(Label("Cancel")))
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
            if (ImGui::BeginCombo(Label("Combat Style"), Tr("Apply preset...")))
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
                ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::Error());
            }
            ImGui::Text("%s  %s", Tr(field.label.c_str()), field.unit.c_str());
            if (spec.parameterSchema == "ToyKit.ExitStage")
            {
                for (const auto& parameter : toy::kit::character::ExitStageParameters)
                {
                    if (key == parameter.key)
                    {
                        BehaviorTip(parameter.help);
                    }
                }
            }
            if (invalid)
            {
                ImGui::PopStyleColor();
            }
            const auto& behavior = draft.states[selected].behavior;
            const auto selectMode = [&](const auto& options)
            {
                int mode = static_cast<int>(value);
                if (ImGui::Combo("##value", &mode, options, static_cast<int>(std::size(options))))
                {
                    values[key] = static_cast<float>(mode);
                }
            };
            if (behavior == "ToyKit.Preset.DodgeAndCounter" && key == "dodgeDirection")
            {
                const char* modes[]{Tr("Backward"), Tr("Random side"), Tr("Alternating sides"), Tr("Mixed")};
                selectMode(modes);
            }
            else if (behavior == "ToyKit.Preset.RangedAndMelee" && key == "closeResponse")
            {
                const char* modes[]{Tr("Automatic"), Tr("Melee first"), Tr("Retreat first"), Tr("Dodge first"), Tr("Ranged only")};
                selectMode(modes);
            }
            else if (behavior == "ToyKit.Preset.RangedAndMelee" && key == "repositionMode")
            {
                const char* modes[]{Tr("Alternating sides"), Tr("Random side"), Tr("Backward")};
                selectMode(modes);
            }
            else if (behavior == "ToyKit.Preset.Caster" && key == "castPattern")
            {
                const char* modes[]{Tr("Cast only"), Tr("Alternate with melee"), Tr("Melee after cycle")};
                selectMode(modes);
            }
            else if (key == "selectionMode" && (spec.parameterSchema == "ToyKit.Preset.IdleVariation" ||
                draft.states[selected].behavior == "ToyKit.Preset.ThreatenAndFlee"))
            {
                const char* modes[]{Tr("Alternate"), Tr("Sequential"), Tr("Random")};
                selectMode(modes);
            }
            else if ((spec.parameterSchema == "ToyKit.Battle" && key == "approachOnAttack") ||
                (field.min == 0 && field.max == 1 && field.step == 1))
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
            if (ImGui::SmallButton(Label("Reset")))
            {
                values.erase(key);
            }
            BehaviorTip(values.contains(key) ? Tr("Restore only this parameter to its default.") :
                                             Tr("This parameter already uses its default."));
            ImGui::EndDisabled();
            if (invalid)
            {
                ErrorText(issue->message);
            }
            ImGui::PopID();
        };
        const bool follow = spec.UsesLeaderDistances();
        constexpr std::array order{"stopDistance", "followDistance", "returnDistance", "maxLeaderDistance"};
        if (follow)
        {
            ImGui::TextWrapped("%s", Tr("Stop < Follow <= Regroup < Disengage. Combat stops beyond Disengage. Target search resumes at Regroup."));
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
                return Tr("Battle");
            }
            if (id == "ToyKit.Flee")
            {
                return Tr("Flee");
            }
            if (id == "ToyKit.Preset.FollowLeader")
            {
                return Tr("FollowLeader");
            }
            if (id == "ToyKit.Preset.Wander")
            {
                return Tr("Wander");
            }
            if (id == "ToyKit.Idle")
            {
                return Tr("Idle##Behavior");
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
                if (spec.UsesLeaderDistances() && actor.role != CharacterRole::Companion)
                {
                    continue;
                }
                option(id);
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", Tr("Only shared fields carry over when changing definitions."));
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
            ImGui::TextDisabled("%s", Tr("Auto uses the selected behavior definition."));
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("Keep settings when changing behavior."));
        }
        Parameters(it->second);
    }

    static void ActionBindings(const rt::CharacterRegistry& registry, const rt::CharacterRegistry::BehaviorSpec& spec,
                               CharacterRole role, toy::kit::character::StateDefinition& row)
    {
        if (spec.actionSlots.empty() && row.actionBindings.empty())
        {
            return;
        }
        if (!ImGui::CollapsingHeader(Label("Action bindings"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }
        ImGui::PushID("ActionBindings");
        for (const auto& [name, slot] : spec.actionSlots)
        {
            ImGui::PushID(name.c_str());
            const auto it = row.actionBindings.find(name);
            const bool overridden = it != row.actionBindings.end();
            const auto value = overridden ? it->second : slot.defaultId;
            const auto accepts = [&](const rt::ActionSpec& action)
            {
                return slot.Accepts(action) && (!action.playerOnly || role == CharacterRole::Player);
            };
            ImGui::Text("%s  (%s)", slot.label.c_str(), name.c_str());
            ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 8);
            if (ImGui::BeginCombo("##Action", value.empty() ? (slot.required ? Tr("Required") : Tr("None")) : value.c_str()))
            {
                if (!slot.required && ImGui::Selectable(Tr("None"), value.empty()))
                {
                    row.actionBindings[name].clear();
                }
                for (const auto& [id, action] : registry.actions)
                {
                    if (accepts(action) && ImGui::Selectable(id.c_str(), id == value))
                    {
                        if (id == slot.defaultId)
                        {
                            row.actionBindings.erase(name);
                        }
                        else
                        {
                            row.actionBindings[name] = id;
                        }
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (overridden)
            {
                if (ImGui::SmallButton(Label("Reset")))
                {
                    row.actionBindings.erase(name);
                }
            }
            else
            {
                ImGui::TextDisabled("%s", Tr("Default"));
            }
            if (!value.empty() && (!registry.actions.contains(value) || !accepts(registry.actions.at(value))))
            {
                ErrorText(Tr("Unavailable action") + std::string("  ") + value);
            }
            ImGui::PopID();
        }
        if (!row.actionBindings.empty() && ImGui::SmallButton(Label("Reset All")))
        {
            row.actionBindings.clear();
        }
        ImGui::PopID();
    }

    // 選択状態に割り当てた実装を調べ、その振る舞いで利用できる引数やアクションを編集する。
    void Inspector(const Project& project, const rt::CharacterResolver& resolver, const CharacterDesc& actor)
    {
        const auto& registry = resolver.registry;
        auto& row = draft.states[selected];
        ImGui::SeparatorText(row.id.c_str());
        if (ImGui::CollapsingHeader(Label("State parameters"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::PushID(row.id.c_str());
            StateParameters(registry, actor);
            ImGui::PopID();
        }
        ImGui::SeparatorText(Tr("Behavior"));
        auto current = registry.behaviors.find(row.behavior);
        const auto assigned = current != registry.behaviors.end() && current->second.preset ? Kind::Preset :
            row.implementation == "C++" ? Kind::Native : Kind::Lua;
        if (browsing != row.id)
        {
            browsing = row.id;
            kind = assigned;
            copyName.clear();
        }
        if (ImGui::RadioButton(Label("Preset"), kind == Kind::Preset))
        {
            kind = Kind::Preset;
        }
        BehaviorTip(Tr("Choose a built-in ToyKit behavior and edit its settings."));
        ImGui::SameLine();
        if (ImGui::RadioButton("C++", kind == Kind::Native))
        {
            kind = Kind::Native;
        }
        BehaviorTip(Tr("Choose a game behavior. Edit its implementation in C++."));
        ImGui::SameLine();
        if (ImGui::RadioButton("Lua", kind == Kind::Lua))
        {
            kind = Kind::Lua;
        }
        BehaviorTip(Tr("Select and edit a Lua behavior."));
        if (kind != assigned)
        {
            ImGui::TextWrapped(Tr("Selecting a candidate changes %s."), row.behavior.c_str());
        }
        if (row.parameterSchema.empty() && !row.parameters.empty())
        {
            ImGui::TextDisabled("%s", Tr("In Auto mode, choosing a different definition resets settings."));
        }
        const bool presets = kind == Kind::Preset;
        if (presets)
        {
            ImGui::SetNextWindowSizeConstraints({ImGui::GetFontSize() * 26, 0}, {FLT_MAX, FLT_MAX});
        }
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##Behavior", kind == assigned ? row.behavior.c_str() : Tr("Select Behavior")))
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
                            next = edits.Copy(project.Paths(), edits.Name(project.Paths(), actor.id + "_" + row.id), resolver, id);
                        }
                        catch (const std::exception& e)
                        {
                            message = e.what();
                            continue;
                        }
                    }
                    if (row.behavior != next)
                    {
                        row.actionBindings.clear();
                        row.signalBindings.clear();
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
                    ImGui::TextWrapped("%s", Tr("No matches. Use Clear to remove the filter."));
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
            ImGui::TextWrapped("%s", Tr("Game not linked. Only settings can be edited."));
        }
        if (spec.preset && spec.create && !spec.script.empty())
        {
            int implementation = row.implementation == "Lua" ? 0 : 1;
            if (ImGui::Combo(Label("Implementation"), &implementation, "Lua\0C++\0"))
            {
                row.implementation = implementation == 0 ? "Lua" : "C++";
            }
            BehaviorTip(Tr("Switch implementation language while keeping parameters and actions."));
        }
        ActionBindings(registry, spec, actor.role, row);
        if (!spec.signalSlots.empty() && ImGui::CollapsingHeader(Label("Self signals"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            const auto& events = project.CurrentEvents();
            for (const auto& [slot, label] : spec.signalSlots)
            {
                ImGui::PushID(slot.c_str());
                const auto it = row.signalBindings.find(slot);
                const std::string value = it == row.signalBindings.end() ? "" : it->second;
                if (ImGui::BeginCombo(label.c_str(), value.empty() ? Tr("None") : value.c_str()))
                {
                    if (ImGui::Selectable(Tr("None"), value.empty()))
                    {
                        row.signalBindings.erase(slot);
                    }
                    for (const auto& [name, event] : events.Definitions())
                    {
                        if (event.SupportsSelfSignal() && ImGui::Selectable(name.c_str(), name == value))
                        {
                            row.signalBindings[slot] = name;
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopID();
            }
        }
        if (spec.preset && !spec.script.empty() && ImGui::CollapsingHeader(Label("Preset options")))
        {
            if (copyName.empty() && ValidId(actor.id))
            {
                copyName = edits.Name(project.Paths(), actor.id + "_" + row.id);
            }
            ImGui::InputText(Label("Lua name"), &copyName);
            ImGui::BeginDisabled(!ValidId(copyName));
            if (ImGui::Button(Label("Convert to Lua")))
            {
                try
                {
                    row.behavior = edits.Copy(project.Paths(), copyName, resolver, row.behavior);
                    row.implementation = "Lua";
                    kind = Kind::Lua;
                    message = Tr("Copied to draft with existing settings.");
                    copyName.clear();
                }
                catch (const std::exception& e)
                {
                    message = e.what();
                }
            }
            ImGui::EndDisabled();
            if (ImGui::TreeNode(Label("View Lua source (read only)")))
            {
                try
                {
                    const auto resolved = resolver.ResolveScript(spec);
                    ImGui::TextUnformatted(resolved.source->c_str());
                }
                catch (const std::exception& e)
                {
                    ImGui::TextUnformatted(e.what());
                }
                ImGui::TreePop();
            }
        }
        if (spec.parameterSchema == "ToyKit.Preset.Patrol" || spec.parameterSchema == "ToyKit.Preset.PatrolOrWatch")
        {
            ImGui::TextWrapped("%s", Tr("Preview uses two temporary points. Set the actual path in Layout."));
        }
        if (kind == Kind::Lua)
        {
            if (ImGui::Button(Label("Expand code")))
            {
                Switch(Mode::Code);
            }
            BehaviorTip(Tr("Expand the Lua editor in this window. Use Back to return."));
            ImGui::SameLine();
            try
            {
                Code(resolver, actor);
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
        if (!ImGui::CollapsingHeader(Label("New Lua Behavior")))
        {
            return;
        }
        ImGui::InputText(Label("Name"), &luaName);
        const auto& templates = LuaTemplates();
        if (ImGui::BeginCombo(Label("Template"), templates[templateIndex].name.c_str()))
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
        if (ImGui::TreeNode(Label("Parameter defaults")))
        {
            for (const auto& param : templates[templateIndex].parameters)
            {
                const auto& f = param.field;
                ImGui::DragFloat(param.key.c_str(), &newDefaults.at(param.key), f.step, f.min, f.max,
                                 "%.2f", ImGuiSliderFlags_AlwaysClamp);
                BehaviorTip((f.label + " " + f.unit).c_str());
            }
            ImGui::InputText(Label("Parameter"), &parameterName);
            ImGui::DragFloat(Label("Default"), &parameterValue, .05f, 0.f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(newSpec.fields.contains(parameterName) || !ValidId(parameterName) ||
                                 !std::isfinite(parameterValue) || parameterValue < 0);
            if (ImGui::Button(Label("Add / update")))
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
                if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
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
            ErrorText(Tr("Invalid name."));
        }
        else if (registry.behaviors.contains(id))
        {
            ErrorText(Tr("A behavior with this name already exists."));
        }
        ImGui::BeginDisabled(!reason.empty() || !ValidId(luaName) || registry.behaviors.contains(id));
        if (ImGui::Button(Label("Create and assign to selected state")))
        {
            try
            {
                edits.Add(project.Paths(), luaName, newSpec, *newSpec.draftSource);
            }
            catch (const std::exception& e)
            {
                message = e.what();
                ImGui::EndDisabled();
                return;
            }
            auto& row = draft.states[selected];
            row.actionBindings.clear();
            row.signalBindings.clear();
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
            message = Tr("Draft ") + id;
            ResetNewLua();
            closeNewLua = true;
        }
        ImGui::EndDisabled();
        if (ImGui::Button(Label("Cancel##NewLua")))
        {
            ResetNewLua();
            closeNewLua = true;
        }
    }

    void Reference(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        if (mode == Mode::Code)
        {
            if (ImGui::Button(showReference ? Label("Hide API Reference") : Label("API Reference")))
            {
                showReference = !showReference;
            }
            return;
        }
        if (ImGui::SmallButton(Label("API Reference")))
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
        ImGui::TextWrapped("%s", Tr("input:pressed(button)  just pressed / input:down(button)  held"));
        ImGui::TextUnformatted("ctx:elapsed()   ctx:param(key)   ctx:actions()   ctx:describe(id)");
        ImGui::TextUnformatted("ctx:getInt(key)   ctx:setInt(key, value)");
        ImGui::TextUnformatted("ctx:hasTarget()   ctx:distance()   ctx:canSee()   ctx:trait(key)");
        ImGui::TextUnformatted("ctx:offsetDistance([x, z])   ctx:targetHomeDistance()");
        if (ImGui::TreeNode(Label("State parameters")))
        {
            const auto& row = draft.states[selected];
            if (registry.behaviors.contains(row.behavior) &&
                (row.parameterSchema.empty() || registry.StandardSchemas().contains(row.parameterSchema) || registry.behaviors.contains(row.parameterSchema)))
            {
                const auto args = registry.ResolveParameters(row);
                if (args.empty())
                {
                    ImGui::TextDisabled("%s", Tr("No parameters"));
                }
                for (const auto& [key, value] : args)
                {
                    ImGui::PushID(key.c_str());
                    const auto call = "ctx:param(\"" + key + "\")";
                    if (ImGui::SmallButton(Label("Copy")))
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
        if (ImGui::TreeNode(Label("Character traits")))
        {
            ImGui::TextUnformatted("hasPatrol (0/1)   healthRatio (nil without HP), meleeReach (Enemy / Companion)");
            ImGui::TextUnformatted("Companion: leaderDistance (-1 if absent)");
            ImGui::TreePop();
        }
        ImGui::TextUnformatted(Tr("ctx:emitSignal(\"Patrol.Provoked\", \"Target\")  to the current target's agent"));
        ImGui::TextUnformatted(Tr("ctx:emitSignal(\"Patrol.Alarm\", \"Broadcast\")  to all agents in the scene, including self"));
        ImGui::TextUnformatted(Tr("ctx:emitSignal(\"Patrol.BossDefeated\", \"Scene\")  notify the scene (in game only)"));
        ImGui::TextUnformatted(Tr("ctx:emitSignal(\"Patrol.Arrived\")  send to the next agent update"));
        ImGui::TextUnformatted(Tr("ctx:request(id [, input]) -> result, handle (ongoing only)"));
        ImGui::TextUnformatted("ctx:status(handle) -> status, elapsed, reason   ctx:cancel(handle) -> bool");
        ImGui::InputText(Label("Search"), &filter);
        const auto& selectedRow = draft.states[selected];
        auto current = registry.behaviors.find(selectedRow.behavior);
        std::vector<std::string> used;
        if (current != registry.behaviors.end())
        {
            for (const auto& [slot, definition] : current->second.actionSlots)
            {
                const auto call = "ctx:requestSlot(\"" + slot + "\")";
                if (ImGui::SmallButton(call.c_str()))
                {
                    ImGui::SetClipboardText(call.c_str());
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%s", definition.label.c_str());
            }
            try
            {
                used = current->second.ResolveActions(selectedRow.actionBindings).ids;
            }
            catch (const std::invalid_argument& error)
            {
                ErrorText(error.what());
            }
        }
        for (const auto& [id, action] : registry.actions)
        {
            if (id.find(filter) == std::string::npos && action.description.find(filter) == std::string::npos)
            {
                continue;
            }
            const bool restricted = action.playerOnly && actor.role != CharacterRole::Player;
            const bool declared = std::ranges::find(used, id) != used.end();
            ImGui::PushID(id.c_str());
            ImGui::SeparatorText(id.c_str());
            ImGui::Text("%s   %s   %s", action.description.c_str(), restricted ? Tr("Player only") : "",
                        declared ? Tr("Used in this state") : "");
            ImGui::TextDisabled(Tr("%s   Priority %d"), action.Ongoing() ? Tr("Ongoing") : Tr("Instant"), action.policy.priority);
            for (const auto& channel : action.policy.channels)
            {
                ImGui::BulletText("%s", channel.c_str());
            }
            if (action.Ongoing())
            {
                ImGui::TextWrapped("%s / %s / %s", action.policy.interruptible ? Tr("Interruptible") : Tr("Uninterruptible"),
                                   action.policy.resumeOnPop ? Tr("Resume on Pop") : Tr("End on Push"),
                                   action.policy.cancelOnDamage ? Tr("Cancel on hit") : Tr("Continue on hit"));
            }
            if (!action.service.empty())
            {
                ImGui::TextDisabled(Tr("Requires %s"), action.service.c_str());
            }
            std::string code = "ctx:request(\"" + id + "\"" + std::string(ActionArguments(action)) + ")";
            if (ImGui::SmallButton(Label("Copy")))
            {
                ImGui::SetClipboardText(code.c_str());
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(code.c_str());
            ImGui::PopID();
        }
        ImGui::PopTextWrapPos();
    }

    void Rules(const CharacterDesc& actor, const rt::CharacterRegistry& registry)
    {
        if (nativeSource)
        {
            ImGui::TextDisabled("%s", Tr("C++  /  Read-only transitions"));
            BehaviorTip(Tr(StructureTip));
            constexpr const char* operations[] = {"Change", "Push", "Pop", "Reset##State"};
            for (const auto& rule : draft.transitions)
            {
                if (rule.from != "*" && rule.from != draft.states[selected].id)
                {
                    continue;
                }
                ImGui::TextWrapped("%s%s  →  %s %s", rule.from == "*" ? Tr("[All] ") : "",
                    rule.name.c_str(), Tr(operations[int(rule.operation)]), rule.to.c_str());
                BehaviorTip(Tr(StructureTip));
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
        if (ImGui::Button(Label("Add transition")))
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
            if (!ImGui::TreeNode("Rule", "%s%s  ->  %s", r.from == "*" ? Tr("[All] ") : "",
                                 r.name.c_str(), r.operation == rt::Operation::Pop ? Tr("Pop") : r.to.c_str()))
            {
                ImGui::PopID();
                continue;
            }
            bool remove = toy::kit::gear::editor::DangerButton(Label("Delete"), {}, true);
            ImGui::SameLine();
            ImGui::BeginDisabled(before < 0);
            bool up = ImGui::SmallButton(Label("Up"));
            ImGui::EndDisabled();
            Choose("From", r.from, sources);
            Trigger(actor, r.name, r.trigger, conditions);
            int op = int(r.operation);
            if (ImGui::Combo(Label("Operation"), &op, toy::kit::gear::Items("Change\0Push\0Pop\0Reset##State\0")))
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

    void Code(const rt::CharacterResolver& resolver, const CharacterDesc& character)
    {
        const auto& registry = resolver.registry;
        const auto& state = draft.states[selected];
        auto it = registry.behaviors.find(state.behavior);
        if (it == registry.behaviors.end() || state.implementation != "Lua" || it->second.preset)
        {
            return;
        }
        const auto& spec = it->second;
        if (script != state.behavior)
        {
            source = *resolver.ResolveScript(spec).source;
            script = state.behavior;
            editor.Open(source);
        }
        ImGui::TextWrapped("%s%s", spec.script.c_str(), spec.draftSource ? " *" : "");
        if (ImGui::Button(Label("Check syntax")))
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
        const auto& usage = editor.Assist(source, registry);
        for (int line : usage.dynamicLines)
        {
            ImGui::TextWrapped(Tr("L%d  Specify dynamic action candidates with -- @action ID."), line);
        }
        if (!usage.ids.empty())
        {
            const auto issue = [&](const std::string& id) -> const char* {
                auto it = registry.actions.find(id);
                if (it == registry.actions.end())
                {
                    return Tr("  Unregistered");
                }
                if (it->second.playerOnly && character.role != CharacterRole::Player)
                {
                    return Tr("  Player only");
                }
                return "";
            };
            const bool missing = std::ranges::any_of(usage.ids, [&](const auto& id) { return *issue(id) != 0; });
            if (ImGui::TreeNode("Used actions", Tr("Actions (%zu)%s"), usage.ids.size(), missing ? Tr("  /  Check required") : ""))
            {
                for (const auto& id : usage.ids)
                {
                    ImGui::BulletText("%s%s", id.c_str(), issue(id));
                }
                ImGui::TreePop();
            }
        }
        const float available = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing();
        editor.Draw(source, std::max(160.f, available), registry, character);
        if (source != before)
        {
            edits.Edit(script, spec, before, source);
        }
    }

    void Save(const Project& project, BehaviorIndex& index, CharacterDesc& character,
              const std::filesystem::path& file, const std::optional<CharacterDesc>& baseline)
    {
        try
        {
            edits.Save(project.Paths(), project.CurrentEvents(), character, draft, saved,
                       {}, file.parent_path(), file.empty() ? nullptr : &baseline.value(), nativeSource);
        }
        catch (const rt::BehaviorSaveError& error)
        {
            switch (error.reason)
            {
            case rt::BehaviorSaveError::Reason::CharacterChanged:
                throw std::runtime_error(Tr("The character was changed outside the editor. Reload it."));
            case rt::BehaviorSaveError::Reason::FixedAssignment:
                throw std::runtime_error(Tr("The state machine is fixed by AssignTo in C++."));
            case rt::BehaviorSaveError::Reason::NativeGraph:
                throw std::runtime_error(Tr("The C++ original cannot be copied or changed."));
            case rt::BehaviorSaveError::Reason::DynamicAction:
                throw std::runtime_error(error.location + Tr(": list dynamic action candidates with -- @action ID."));
            }
            throw;
        }
        index.Refresh(project.Paths(), project.CurrentEvents());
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
            message += Tr(" / Save the character to keep this assignment.");
        }
    }

public:
    void EventDefinitions(const Project& project) { eventPanel.Draw(project); }
    void ReportError(const std::string& text) { operationError = text; }
    const BehaviorDraft& Edits() const { return edits; }
    bool Dirty() const { return creating || !edits.scripts.empty() || Changed(); }
    void Open(const rt::StateGraph& d, bool native = false)
    {
        definitions->Clear();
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
        if (!ImGui::CollapsingHeader(Label("Edit Lua / selected state")))
        {
            return;
        }
        if (!message.empty())
        {
            ImGui::TextWrapped("%s", message.c_str());
        }
        try
        {
            auto resolver = rt::CharacterResolver::ForProject(project.Paths(), character, definitions);
            edits.Apply(resolver.registry);
            Code(resolver, character);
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
            if (ImGui::Button(Label("Close")))
            {
                *inlineVisible = false;
            }
            ImGui::SameLine();
        }
        auto resolver = rt::CharacterResolver::ForProject(project.Paths(), character, definitions);
        auto& registry = resolver.registry;
        edits.Apply(registry);
        try
        {
            rt::ValidateBehaviorDraft(registry, eventPanel.Registry(), character, draft);
        }
        catch (const std::exception& e)
        {
            validation = e.what();
        }
        ImGui::BeginDisabled(!validation.empty());
        const bool save = ImGui::Button(creating ? Label("Save & assign") : nativeSource ? Label("Save overrides") : Label("Save"));
        BehaviorTip(!validation.empty() ? validation.c_str() : nativeSource ?
            Tr("Save only this character's behavior and parameter overrides. The C++ original stays unchanged.") :
            creating || shared ? Tr("Create a dedicated graph and save the character assignment.") :
                                 Tr("Save the graph and its active Lua scripts."));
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
        bool reload = ImGui::Button(Label("Reload"));
        BehaviorTip(Tr("Discard unsaved changes and reload saved settings."));
        if (reload && Dirty())
        {
            ImGui::OpenPopup(Label("Discard changes?"));
            reload = false;
        }
        if (ImGui::BeginPopupModal(Label("Discard changes?"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved behavior and Lua changes?"));
            bool discard = ImGui::Button(Label("Discard"));
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")) || discard)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
            reload = discard;
        }
        if (reload)
        {
            index.Refresh(project.Paths(), project.CurrentEvents());
            Open(index.Effective(character), index.nativeOnly.contains(index.Id(character)));
            return;
        }
        const auto blocked = registry.UnlinkedDependency(draft);
        ImGui::SameLine();
        ImGui::BeginDisabled(character.role == CharacterRole::None || !validation.empty() || !blocked.empty());
        bool play = ImGui::Button(Label("Play"));
        BehaviorTip(character.role == CharacterRole::None ? Tr("Select a role to test the character.") :
            !validation.empty() ? validation.c_str() : !blocked.empty() ? blocked.c_str() :
            Tr("Preview the character with unsaved behavior and settings."));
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
        if (ImGui::Button(Label("More")))
        {
            ImGui::OpenPopup("Options");
        }
        BehaviorTip(nativeSource ? Tr("Choose Reset overrides to restore the original C++ settings.") : Tr("Create from a preset or duplicate a graph."));
        bool duplicate = false;
        bool restore = false;
        bool choose = false;
        if (ImGui::BeginPopup("Options"))
        {
            choose = ImGui::MenuItem(Label("New from preset..."), nullptr, false, !nativeSource && !opened.empty() && !Dirty());
            BehaviorTip(nativeSource ? Tr(StructureTip) : Dirty() ? Tr("Save or reload first.") : Tr("Create another graph from a preset."));
            if (nativeSource && registry.nativeGraphs.contains(draft.id))
            {
                restore = ImGui::MenuItem(Label("Reset overrides"), nullptr, false, !Dirty());
                BehaviorTip(Dirty() ? Tr("Save or reload first.") :
                    Tr("Restore all states from C++. Saved overrides remain until you click Save overrides."));
            }
            duplicate = ImGui::MenuItem(Label("Duplicate graph..."), nullptr, false, !nativeSource && !opened.empty() && validation.empty());
            BehaviorTip(nativeSource ? Tr(StructureTip) : Tr("Duplicate and assign the current graph."));
            ImGui::EndPopup();
        }
        if (choose)
        {
            selectedPreset = DefaultMachine(character.role);
            ImGui::OpenPopup(Label("New State Graph"));
        }
        if (ImGui::BeginPopupModal(Label("New State Graph"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            MachinePicker(character, selectedPreset);
            ImGui::TextUnformatted(Tr("Create a new draft. Saving creates a dedicated JSON file and changes the assignment."));
            const bool create = ImGui::Button(Label("Create draft"));
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")) || create)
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
            message = Tr("Loaded the C++ original. Use Save overrides to clear overrides.");
            return;
        }
        if (creating)
        {
            ImGui::TextWrapped("%s", Tr("New graph  /  Saving writes dedicated JSON and character settings."));
        }
        else if (nativeSource)
        {
            ImGui::TextDisabled("%s", Tr("C++  /  Fixed structure. Only behavior and parameters are editable."));
        }
        if (duplicate)
        {
            ImGui::OpenPopup(Label("Duplicate graph"));
        }
        if (ImGui::BeginPopupModal(Label("Duplicate graph"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Duplicate and assign behavior and Lua, then save character settings."));
            ImGui::BeginDisabled(!validation.empty());
            bool confirm = ImGui::Button(Label("Duplicate & save"));
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")) || confirm)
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
            ImGui::TextWrapped("%s", Tr("Save to create dedicated behavior and save character settings."));
        }
        if (!validation.empty())
        {
            ErrorText(Tr("Cannot save or play  ") + validation);
        }
        if (!operationError.empty())
        {
            if (ImGui::SmallButton(Label("Dismiss")))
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
                issue += Tr("  Skipped because unused  ") + id;
            }
        }
        Modes(registry);
        const float width = ImGui::GetContentRegionAvail().x;
        const float footer = ImGui::GetFrameHeightWithSpacing();
        const bool narrow = width < 510.f;
        if (mode == Mode::Graph)
        {
            Graph(character, registry, narrow, footer);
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
                        Code(resolver, character);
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
                            ImGui::TextDisabled("%s", Tr("C++  /  Read-only agent"));
                            BehaviorTip(Tr(StructureTip));
                        }
                        ImGui::TextWrapped("%s", Tr("Shared by all states. Set the distance to end combat in Battle state parameters."));
                    }
                    else
                    {
                        Inspector(project, resolver, character);
                        if (ImGui::CollapsingHeader(Label("Transitions"), ImGuiTreeNodeFlags_DefaultOpen))
                        {
                            Rules(character, registry);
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
            ImGui::TextDisabled("%s", Dirty() ? Tr("Unsaved") : Tr("Ready"));
        }
        else
        {
            if (ImGui::SmallButton(Label("Details")))
            {
                ImGui::OpenPopup("Status");
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(status == "Saved" ? Tr("Saved") : status.c_str());
            if (ImGui::BeginPopup("Status"))
            {
                ImGui::PushTextWrapPos(420);
                for (const auto* text : {&issue, &message, &registry.catalogStatus})
                {
                    if (!text->empty())
                    {
                        ImGui::TextUnformatted(*text == "Saved" ? Tr("Saved") : text->c_str());
                    }
                }
                ImGui::PopTextWrapPos();
                ImGui::EndPopup();
            }
        }
    }
};
} // namespace character_designer
