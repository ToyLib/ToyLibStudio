#include "BehaviorDesigner.h"
#include "GearUI/Theme.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include "GearUI/EditorUI.h"

namespace character_designer
{
void BehaviorTip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
    {
        ImGui::SetTooltip("%s", text);
    }
}

const toy::kit::StateMachineOption* DefaultMachine(CharacterRole role)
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
    throw std::logic_error(Tr("Missing default state machine preset."));
}

void MachinePicker(const CharacterDesc& actor, const toy::kit::StateMachineOption*& selected)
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

void BehaviorDesigner::ErrorText(const std::string& text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::Error());
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

void BehaviorDesigner::Choose(const char* label, std::string& value, const std::vector<std::string>& items)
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

bool BehaviorDesigner::CanEditCode(const rt::CharacterRegistry& registry) const
{
    const auto& row = draft.states[selected];
    const auto it = registry.behaviors.find(row.behavior);
    return row.implementation == "Lua" && it != registry.behaviors.end() &&
           !it->second.preset && !it->second.script.empty();
}

void BehaviorDesigner::Switch(Mode next)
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

void BehaviorDesigner::Modes(const rt::CharacterRegistry& registry)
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

void BehaviorDesigner::Save(const Project& project, BehaviorIndex& index, CharacterDesc& character,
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

void BehaviorDesigner::Open(const rt::StateGraph& d, bool native)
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

void BehaviorDesigner::PreviewCode(const Project& project, const CharacterDesc& character)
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

void BehaviorDesigner::Draw(const Project& project, BehaviorIndex& index, CharacterDesc& character,
                            bool* inlineVisible, const std::function<void(const CharacterDesc&, const rt::StateGraph&)>& preview,
                            const std::filesystem::path& opened,
                            const std::optional<CharacterDesc>& baseline, std::function<void()> remember, std::string validation)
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

} // namespace character_designer
