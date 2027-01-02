#include "BehaviorDesigner.h"
#include "GearUI/Theme.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include "GearUI/EditorUI.h"

namespace character_designer
{
void BehaviorDesigner::States(const CharacterDesc& actor)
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

void BehaviorDesigner::Parameters(const rt::CharacterRegistry::BehaviorSpec& spec)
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
                if (ImGui::Selectable(Label(CombatStyleNames[static_cast<int>(style)])))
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

void BehaviorDesigner::StateParameters(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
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

void BehaviorDesigner::ActionBindings(const rt::CharacterRegistry& registry, const rt::CharacterRegistry::BehaviorSpec& spec,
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
            if (!slot.required && ImGui::Selectable(Label("None"), value.empty()))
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

void BehaviorDesigner::Inspector(const Project& project, const rt::CharacterResolver& resolver, const CharacterDesc& actor)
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
                if (ImGui::Selectable(Label("None"), value.empty()))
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
}
