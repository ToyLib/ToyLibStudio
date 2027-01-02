#include "BehaviorDesigner.h"
#include "GearUI/Theme.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include "GearUI/EditorUI.h"

namespace character_designer
{
void BehaviorDesigner::ResetNewLua()
{
    luaName.clear();
    parameterName.clear();
    parameterValue = 0;
    newSpec = {};
    templateIndex = 0;
}

void BehaviorDesigner::NewLua(const Project& project, const rt::CharacterRegistry& registry, CharacterRole role)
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
    if (ImGui::BeginCombo(Label("Template"), Tr(templates[templateIndex].name.c_str())))
    {
        for (std::size_t i = 0; i < templates.size(); ++i)
        {
            if (ImGui::Selectable(Label(templates[i].name.c_str()), i == templateIndex) && i != templateIndex)
            {
                templateIndex = i;
                newSpec = {};
                parameterName.clear();
                parameterValue = 0;
            }
            BehaviorTip(Tr(templates[i].description.c_str()));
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

void BehaviorDesigner::Reference(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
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

void BehaviorDesigner::ReferenceContents(const rt::CharacterRegistry& registry, const CharacterDesc& actor)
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
        ImGui::TextUnformatted(Tr("hasPatrol (0/1)   healthRatio (nil without HP), meleeReach (Enemy / Companion)"));
        ImGui::TextUnformatted(Tr("Companion: leaderDistance (-1 if absent)"));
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

void BehaviorDesigner::Rules(const CharacterDesc& actor, const rt::CharacterRegistry& registry)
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

void BehaviorDesigner::Code(const rt::CharacterResolver& resolver, const CharacterDesc& character)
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
}
