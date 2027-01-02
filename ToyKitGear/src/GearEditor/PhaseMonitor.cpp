#include "GearUI/EventText.h"
#include "GearUI/Text.h"
#include "GearEditor/PhaseMonitor.h"
#include "GearUI/Theme.h"
#include "KitScenario/ScenarioDesc.h"
#include "KitCore/Flow/GameFlow.h"
#include <imgui_stdlib.h>
#include <algorithm>
#include <sstream>
#include "Engine/Core/StartupSettings.h"
#include <SDL3/SDL.h>
#include <filesystem>

namespace toy::kit::gear
{
namespace
{
#if defined(_WIN32) || defined(__APPLE__)
std::string LaunchEditor(const char** args)
{
#ifdef _WIN32
    // VS Code のデバッグ起動で継承する Node.js 実行指定を子プロセスだけから外す。
    auto* environment = SDL_CreateEnvironment(true);
    if (!environment)
    {
        return SDL_GetError();
    }
    const auto properties = SDL_CreateProperties();
    SDL_Process* process{};
    if (properties && SDL_UnsetEnvironmentVariable(environment, "ELECTRON_RUN_AS_NODE") &&
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args) &&
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, environment))
    {
        process = SDL_CreateProcessWithProperties(properties);
    }
    SDL_DestroyProperties(properties);
    SDL_DestroyEnvironment(environment);
#else
    auto* process = SDL_CreateProcess(args, false);
#endif
    if (!process)
    {
        return SDL_GetError();
    }
    SDL_DestroyProcess(process);
    return {};
}
#endif

std::string OpenSource(std::source_location location)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto file = fs::absolute(fs::u8path(location.file_name()), ec);
    if (ec || !fs::is_regular_file(file, ec))
    {
        return std::string(Tr("Source not found  ")) + location.file_name();
    }
    const auto editor = ReadStartupSettings().sourceEditor;
    const auto line = std::to_string(location.line());
#ifdef _WIN32
    // URL の関連付けに依存せず、ユーザー用・システム用の順に VS Code を探す。
    if (editor != "Cursor")
    {
        for (const auto* variable : {"LOCALAPPDATA", "ProgramFiles", "ProgramFiles(x86)"})
        {
            const auto* root = SDL_getenv(variable);
            if (!root || !*root)
            {
                continue;
            }
            std::string executable = root;
            if (std::string_view(variable) == "LOCALAPPDATA")
            {
                executable += "\\Programs";
            }
            executable += "\\Microsoft VS Code\\Code.exe";
            if (SDL_GetPathInfo(executable.c_str(), nullptr))
            {
                const auto path = file.u8string();
                const auto target = std::string(path.begin(), path.end()) + ":" + line;
                const char* args[]{executable.c_str(), "--goto", target.c_str(), nullptr};
                return LaunchEditor(args);
            }
        }
    }
#elif defined(__APPLE__)
    if (editor == "Xcode")
    {
        const char* args[]{"/usr/bin/xed", "--line", line.c_str(), file.c_str(), nullptr};
        return LaunchEditor(args);
    }
#endif
    std::string url = editor == "Cursor" ? "cursor://file" : "vscode://file";
    const auto path = file.generic_u8string();
    if (!path.starts_with(u8"/"))
    {
        url += '/';
    }
    constexpr char kHex[]{"0123456789ABCDEF"};
    for (const auto c : path)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            std::u8string_view(u8"/:._~-").find(c) != std::u8string_view::npos)
        {
            url += static_cast<char>(c);
        }
        else
        {
            url += '%';
            url += kHex[c >> 4];
            url += kHex[c & 15];
        }
    }
    url += ":" + line;
    return SDL_OpenURL(url.c_str()) ? "" : SDL_GetError();
}

std::string Value(const EventValue& value)
{
    std::ostringstream out;
    std::visit([&](const auto& field)
    {
        out << std::boolalpha << field;
    }, value);
    return out.str();
}

std::string Outcome(const PhaseRecord& record)
{
    using Status = PhaseDecision::Status;
    const auto& decision = record.decision;
    switch (decision.status)
    {
    case Status::Disabled: return Tr("Progress paused by game");
    case Status::ChangingScene: return Tr("Changing scenes");
    case Status::NoPhase: return Tr("No phase");
    case Status::PreviousPhase: return Tr("Emitted in previous phase");
    case Status::OutsideScope: return Tr("Outside event scope");
    case Status::Evaluated: break;
    }
    if (decision.selected)
    {
        return "→ " + decision.state.routes.at(*decision.selected).route.next;
    }
    bool named{};
    bool objective{};
    bool unmet{};
    for (const auto& row : decision.state.routes)
    {
        named |= row.route.when.event == record.event.name;
        if (row.route.when.Matches(record.event))
        {
            if (!row.route.objective.empty())
            {
                objective = true;
            }
            else if (row.conditionsMet)
            {
                return Tr("Waiting for event count");
            }
            else
            {
                unmet = true;
            }
        }
    }
    if (unmet)
    {
        return Tr("Conditions not met");
    }
    if (objective)
    {
        return Tr("Waiting for objectives");
    }
    return named ? Tr("Filter mismatch") : Tr("No matching transition");
}

void DrawValues(const PhaseSnapshot& state, const EventRegistry& registry, const PhaseDecision* decision,
                std::optional<PhaseJump>& jump)
{
    ImGui::SeparatorText(Tr("Progress key"));
    auto show = [&](const std::string& id, const std::string& label)
    {
        const auto it = state.values.find(id);
        std::string value = it == state.values.end() ? Tr("Unset") : std::to_string(it->second);
        bool changed{};
        if (decision && it != state.values.end())
        {
            const auto old = decision->before.find(id);
            changed = old == decision->before.end() || old->second != it->second;
            if (changed)
            {
                value = (old == decision->before.end() ? Tr("Unset") : std::to_string(old->second)) + " → " + value;
            }
        }
        ImGui::TextColored(changed ? theme::Accent() : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                           "%s   %s", label.c_str(), value.c_str());
        ImGui::PushID(id.c_str());
        if (ImGui::SmallButton(Label("Progress key definition")))
        {
            jump = PhaseJump{PhaseJump::Target::Progress, id};
        }
        ImGui::PopID();
        if (id != label)
        {
            ImGui::TextDisabled("%s", id.c_str());
        }
    };
    for (const auto& [id, label] : registry.ProgressKeys())
    {
        show(id, label);
    }
    for (const auto& [id, value] : state.values)
    {
        if (!registry.ProgressKeys().contains(id))
        {
            show(id, id);
        }
    }
    if (registry.ProgressKeys().empty() && state.values.empty())
    {
        ImGui::TextDisabled("%s", Tr("No progress keys"));
    }
    if (!state.objectives.empty())
    {
        ImGui::SeparatorText(Tr("Objective"));
        for (const auto& [id, goal] : state.objectives)
        {
            ImGui::TextColored(goal.Complete() ? theme::Accent() : theme::Warning(),
                               "%s  %d / %d  %s", id.c_str(), goal.current, goal.required,
                               goal.Complete() ? Tr("Complete") : Tr("Incomplete"));
            if (goal.lost || goal.missingSeconds > 0)
            {
                ImGui::TextWrapped(Tr("Spawned %d  Lost %d  Waiting %.1f s"), goal.spawned, goal.lost, goal.missingSeconds);
            }
        }
    }
}

void DrawRoutes(const PhaseSnapshot& state, const PhaseRecord* record, const std::string& scene,
                std::optional<PhaseJump>& jump)
{
    if (state.routes.empty())
    {
        ImGui::TextDisabled("%s", Tr("No transitions in this phase"));
    }
    for (size_t i = 0; i < state.routes.size(); ++i)
    {
        const auto& row = state.routes[i];
        const auto& route = row.route;
        const auto& when = route.when;
        const auto* event = record ? &record->event : nullptr;
        const bool named = event && event->name == when.event;
        const bool chosen = record && record->decision.selected == i;
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, chosen ? theme::Accent() : theme::Info());
        ImGui::TextWrapped("%zu  %s → %s", i + 1, when.event.c_str(), route.next.c_str());
        ImGui::PopStyleColor();
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton(Label("Transition settings")))
        {
            jump = PhaseJump{PhaseJump::Target::Transition, state.phase, scene, static_cast<int>(i), route};
        }
        ImGui::PopID();
        if (chosen)
        {
            ImGui::TextColored(theme::Accent(), "%s", Tr("Transition taken"));
        }
        else if (record && record->decision.selected && i > *record->decision.selected)
        {
            ImGui::TextDisabled("%s", Tr("Skipped because an earlier transition matched"));
        }
        else if (event && !named)
        {
            ImGui::TextDisabled("%s", Tr("Waiting for a different event"));
        }
        for (const auto& [field, expected] : when.filter)
        {
            std::string detail = field + " = " + Value(expected);
            const bool failed = named && (!event->payload.contains(field) || event->payload.at(field) != expected);
            if (failed)
            {
                detail += Tr("   Received ");
                detail += (event->payload.contains(field) ? Value(event->payload.at(field)) : Tr("None"));
            }
            ImGui::PushStyleColor(ImGuiCol_Text, failed ? theme::Warning() : theme::Muted());
            ImGui::TextWrapped("%s", detail.c_str());
            ImGui::PopStyleColor();
        }
        if (!route.objective.empty())
        {
            ImGui::TextWrapped(Tr("Objective %s  (all objectives required)"), route.objective.c_str());
        }
        else if (when.count > 1)
        {
            ImGui::Text(Tr("Event count  %d / %d"), row.hits, when.count);
        }
        if (!route.conditions.empty())
        {
            ImGui::TextColored(row.conditionsMet ? theme::Accent() : theme::Warning(), "%s  %s",
                route.matchAny ? "OR" : "AND", row.conditionsMet ? Tr("Met") : Tr("Not met"));
        }
        for (size_t j = 0; j < route.conditions.size(); ++j)
        {
            const auto& test = route.conditions[j];
            const auto actual = row.actual[j];
            const bool ok = actual && test.Matches(*actual);
            using Comparison = ProgressCondition::Comparison;
            const std::array kOperators{"== ", "!= ", ">= ", "<= ", Tr("On"), Tr("Off")};
            std::string expected = kOperators.at(static_cast<size_t>(test.comparison));
            std::string value = actual ? std::to_string(*actual) : Tr("Unset");
            if (test.IsObjective())
            {
                expected = test.comparison == Comparison::Set ? Tr("Complete") : Tr("Incomplete");
                value = actual.value_or(0) ? Tr("Complete") : Tr("Incomplete");
            }
            else if (test.comparison < Comparison::Set)
            {
                expected += std::to_string(test.value);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ok ? theme::Accent() : theme::Warning());
            ImGui::TextWrapped(Tr("%s  %s%s  %s  (actual %s)"), ok ? "OK" : Tr("Failed##Condition"),
                test.IsObjective() ? Tr("Objective / ") : "", test.key.c_str(), expected.c_str(), value.c_str());
            ImGui::PopStyleColor();
        }
    }
}
}

void PhaseMonitor::Draw(PhaseHistory& history, const EventRegistry& registry, GameFlow* flow)
{
    std::optional<PhaseJump> request;
    if (!mError.empty())
    {
        ImGui::TextWrapped("%s", mError.c_str());
        if (ImGui::SmallButton(Label("Close")))
        {
            mError.clear();
        }
    }
    const auto& records = history.Records();
    auto* scene = flow ? flow->CurrentScene() : nullptr;
    ImGui::TextColored(theme::Accent(), "%s", flow ? Tr("LIVE  /  Phase Designer") : Tr("Phase Designer  /  Last run"));
    if (scene)
    {
        ImGui::SameLine();
        ImGui::Text("%s / %s", scene->GetSceneID(), scene->Phases().Current().c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Follow latest")))
    {
        mPinned.reset();
    }
    if (flow)
    {
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear history")))
        {
            history.Clear();
            mPinned.reset();
        }
    }
    ImGui::Separator();
    const float width = ImGui::GetContentRegionAvail().x;
    const PhaseRecord* selected = mPinned ? &*mPinned : nullptr;
    ImGui::BeginChild("History", {width * .32f, 0}, true);
    ImGui::SeparatorText(Tr("Event history  /  Newest first"));
    ImGui::TextDisabled(Tr("%zu / %zu events   Select to pin details"), records.size(), PhaseHistory::kCapacity);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", Tr("Event, scene, phase, script or node"), &mSearch);
    ImGui::Checkbox(Label("Only show transition candidates or value changes"), &mRelevantOnly);
    ImGui::BeginChild("Records");
    for (auto it = records.rbegin(); it != records.rend(); ++it)
    {
        const auto& row = *it;
        const auto& state = row.decision.state;
        const auto& trace = row.event.scenario;
        const auto matches = [&](const std::string& value)
        {
            return value.find(mSearch) != std::string::npos;
        };
        if (!mSearch.empty() && !matches(row.event.name) && !matches(row.scene) && !matches(state.phase) &&
            !(trace && (matches(trace->eventID) || matches(trace->lineID))))
        {
            continue;
        }
        if (mRelevantOnly && !row.decision.selected && row.decision.before == state.values &&
            std::ranges::none_of(state.routes, [&](const auto& item)
            {
                return item.route.when.event == row.event.name;
            }))
        {
            continue;
        }
        if (!selected)
        {
            selected = &row;
        }
        const auto label = "#" + std::to_string(row.number) + "  " + row.event.name;
        if (ImGui::Selectable(label.c_str(), selected->number == row.number))
        {
            mPinned = row;
            selected = &*mPinned;
        }
        if (trace)
        {
            ImGui::TextWrapped("%s / %s", trace->eventID.c_str(), trace->lineID.c_str());
        }
        ImGui::TextWrapped("%s / %s   %s", row.scene.c_str(), state.phase.c_str(), Outcome(row).c_str());
        ImGui::Separator();
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Decision", {flow ? width * .39f : 0.f, 0}, true);
    if (selected)
    {
        const auto& record = *selected;
        ImGui::TextDisabled("%s  #%llu   +%.3f s", mPinned ? Tr("Pinned") : Tr("Latest"),
            static_cast<unsigned long long>(record.number), record.seconds);
        ImGui::TextWrapped("%s / %s", record.scene.c_str(), record.decision.state.phase.c_str());
        ImGui::TextWrapped("%s   [%s]", record.event.name.c_str(), EventScopeText(record.event.scope));
        ImGui::TextColored(record.decision.selected ? theme::Accent() : theme::Warning(), "%s", Outcome(record).c_str());
        if (ImGui::SmallButton(Label("Event definition")))
        {
            request = PhaseJump{PhaseJump::Target::Event, record.event.name};
        }
        const auto location = record.location;
        if (location.line() && *location.file_name())
        {
            ImGui::SameLine();
            if (ImGui::SmallButton(Label("C++ source")))
            {
                mError = OpenSource(location);
            }
            ImGui::SetItemTooltip("%s:%u\n%s", location.file_name(), location.line(), location.function_name());
            const auto path = std::string_view(location.file_name());
            ImGui::TextWrapped("%s:%u", path.substr(path.find_last_of("/\\") + 1).data(), location.line());
        }
        if (const auto& trace = record.event.scenario)
        {
            ImGui::TextWrapped("%s / %s", trace->eventID.c_str(), trace->lineID.c_str());
            if (ImGui::SmallButton(Label("Scenario node")))
            {
                request = PhaseJump{.target = PhaseJump::Target::Scenario, .scenario = trace};
            }
            const auto& selection = trace->selection;
            if (selection && (selection->choice || selection->route.next.empty()))
            {
                if (selection->choice)
                {
                    ImGui::TextWrapped("%s  #%d  %s", selection->lineID.c_str(), selection->index + 1,
                                       selection->choice->c_str());
                }
                if (ImGui::SmallButton(selection->choice ? Label("Choice settings") : Label("End settings")))
                {
                    request = PhaseJump{.target = PhaseJump::Target::ScenarioRoute, .scenario = trace};
                }
            }
        }
        const auto& source = record.event.source;
        if (source.instanceId || !source.definitionId.empty() || !source.placementId.empty())
        {
            ImGui::TextWrapped(Tr("Source  %s  %s  #%llu"), source.definitionId.c_str(), source.placementId.c_str(),
                               static_cast<unsigned long long>(source.instanceId));
        }
        for (const auto& [name, value] : record.event.payload)
        {
            ImGui::TextWrapped("%s = %s", name.c_str(), Value(value).c_str());
        }
        DrawValues(record.decision.state, registry, &record.decision, request);
        ImGui::SeparatorText(Tr("Conditions when the event was processed"));
        DrawRoutes(record.decision.state, &record, record.scene, request);
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("No matching events"));
    }
    ImGui::EndChild();
    if (flow)
    {
        ImGui::SameLine();
        ImGui::BeginChild("Current", {}, true);
        ImGui::TextColored(theme::Accent(), "%s", Tr("Current state"));
        if (scene)
        {
            const auto state = scene->Phases().Inspect();
            DrawValues(state, registry, nullptr, request);
            ImGui::SeparatorText(Tr("Next transition conditions"));
            DrawRoutes(state, nullptr, scene->GetSceneID(), request);
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("Loading scene"));
        }
        ImGui::EndChild();
    }
    if (request && !flow)
    {
        mJump = std::move(request);
    }
    else if (request)
    {
        mConfirm = std::move(request);
        ImGui::OpenPopup(Label("Open settings"));
    }
    if (ImGui::BeginPopupModal(Label("Open settings"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted(Tr("Stop playback and open settings in Phase Designer?"));
        if (ImGui::Button(Label("Stop and open")))
        {
            mJump = std::exchange(mConfirm, std::nullopt);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")))
        {
            mConfirm.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
}
