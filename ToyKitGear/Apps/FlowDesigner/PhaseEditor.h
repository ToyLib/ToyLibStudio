#pragma once

#include "GearUI/ChoiceText.h"
#include "GearUI/Theme.h"
#include "GearUI/BGMFields.h"
#include "Document.h"
#include "RenameDialog.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../EventFilterEditor.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <type_traits>

namespace flow_designer {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct PhaseEditor
{
    PhaseDraft draft;
    std::string selected, openEvent, problem;
    RenameDialog renamePhase;
    std::vector<fs::path> scenes;
    std::vector<std::string> tracks;
    bool focus{};
    int focusRoute{-1};
    int markedRoute{-1};
    double markUntil{};

    void ScanScenes(const toy::kit::DefinitionPaths& paths)
    {
        std::vector<fs::path> found;
        for (const auto& id : toy::kit::SceneCatalog(paths).ids)
        {
            found.push_back(paths.Resolve(toy::kit::DefinitionPaths::Scene(id)));
        }
        scenes = std::move(found);
    }

    void Select(std::string id)
    {
        markedRoute = -1;
        selected = std::move(id);
        problem.clear();
    }

    void Open(const toy::kit::DefinitionPaths& paths, const fs::path& scene)
    {
        draft.Open(paths, scene);
        Select(draft.data.initial);
        focus = true;
    }

    auto& Phases() { return draft.data.phases; }

    void Add()
    {
        int index = 1;
        std::string id;
        do
        {
            id = "Phase" + std::to_string(index++);
        } while (Phases().contains(id));
        Phases().try_emplace(id);
        Select(id);
        focus = true;
    }

    std::vector<std::string> Order() const
    {
        return draft.data.ProgressionOrder();
    }

    bool Graph()
    {
        bool openDetails = false;
        const auto ids = Order();
        const float width = std::max(180.f, ImGui::GetContentRegionAvail().x - 90.f);
        const float line = ImGui::GetTextLineHeightWithSpacing();
        auto* draw = ImGui::GetWindowDrawList();
        const auto origin = ImGui::GetCursorScreenPos();
        const float x = origin.x + 40;
        float y = origin.y + 18;
        const auto rows = [](const auto& phase)
        {
            return phase.transitions.size() + std::ranges::count_if(phase.transitions, [](const auto& route)
            {
                return !route.conditions.empty();
            });
        };
        std::map<std::string, float> centers;
        for (const auto& id : ids)
        {
            const auto& phase = Phases().at(id);
            centers[id] = y + 16;
            y += 72 + line * (1 + rows(phase));
        }
        for (const auto& id : ids)
        {
            const auto& phase = Phases().at(id);
            const auto& routes = phase.transitions;
            const float top = centers.at(id) - 16;
            const float height = 42 + line * (1 + rows(phase));
            const bool active = selected == id;
            const auto palette = toy::kit::gear::theme::Graph();
            const auto accent = active ? palette.accent : palette.border;
            ImGui::PushID(id.c_str());
            ImGui::SetCursorScreenPos({x, top});
            if (ImGui::InvisibleButton("card", {width, height}))
            {
                Select(id);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
            {
                Select(id);
                openDetails = true;
            }
            if (focus && active)
            {
                ImGui::SetScrollHereY(.4f);
                focus = false;
            }
            draw->AddRectFilled({x,top},{x+width,top+height},ImGui::IsItemHovered() ?
                palette.selected : palette.node, 7);
            draw->AddRect({x,top},{x+width,top+height},accent,7);
            draw->PushClipRect({x+4,top},{x+width-4,top+height},true);
            const auto title = (id == ids.front() ? std::string(Tr("Initial")) + "  /  " : "") + id;
            draw->AddText({x+12,top+9},accent,title.c_str());
            const auto summary = std::string(Tr("Enemy spawners")) + "  " + std::to_string(phase.spawners.size())
                + "     " + Tr("Scenario triggers") + "  " + std::to_string(phase.events.size());
            draw->AddText({x+12,top+12+line},palette.detail,summary.c_str());
            draw->PopClipRect();
            float row = top + 20 + 2*line;
            for (const auto& route : routes)
            {
                const auto to = route.next;
                const auto condition = route.when.event + " x " + std::to_string(route.when.count);
                draw->PushClipRect({x+4,top},{x+width-4,top+height},true);
                draw->AddText({x+12,row},palette.gold,(condition+"  ->  "+to).c_str());
                if (!route.conditions.empty())
                {
                    const std::array kOperators{" == ", " != ", " >= ", " <= ", Tr(" ON"), Tr(" OFF")};
                    std::string summaryText;
                    for (const auto& test : route.conditions)
                    {
                        if (!summaryText.empty())
                        {
                            summaryText += route.matchAny ? " OR " : " AND ";
                        }
                        if (test.IsObjective())
                        {
                            summaryText += Tr("Objective ") + test.key +
                                (test.comparison == toy::kit::ProgressCondition::Comparison::Set ? Tr(" complete") : Tr(" incomplete"));
                            continue;
                        }
                        summaryText += test.key + kOperators.at(static_cast<size_t>(test.comparison));
                        if (test.comparison < toy::kit::ProgressCondition::Comparison::Set)
                        {
                            summaryText += std::to_string(test.value);
                        }
                    }
                    draw->AddText({x+24,row+line},palette.detail,summaryText.c_str());
                }
                draw->PopClipRect();
                const float end = centers.at(to);
                const float side = end > row ? 1.f : -1.f;
                const float edge = side > 0 ? x + width : x;
                const float bend = edge + side * (active ? 42.f : 26.f);
                draw->AddBezierCubic({edge,row+7},{bend,row+7},{bend,end},{edge,end},accent,active ? 2.f : 1.f);
                draw->AddTriangleFilled({edge,end},{edge+side*8,end-4},{edge+side*8,end+4},accent);
                row += route.conditions.empty() ? line : 2 * line;
            }
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos({origin.x,y});
        ImGui::Dummy({width+80,1});
        return openDetails;
    }

    static void Pick(const char* label, std::string& field, const std::vector<std::string>& ids)
    {
        const auto current = field;
        if (ImGui::BeginCombo(Label(label),current.c_str()))
        {
            for (const auto& id : ids)
            {
                if (ImGui::Selectable(id.c_str(),current == id))
                {
                    field = id;
                }
            }
            ImGui::EndCombo();
        }
    }

    template<class T, class Draw>
    void Items(std::vector<T>& items, const char* key, const char* label, const T& initial, Draw draw, bool canAdd = true)
    {
        ImGui::PushID(key);
        ImGui::SeparatorText(Tr(label));
        if (!items.empty())
        {
            for (int i = 0; i < static_cast<int>(items.size()); ++i)
            {
                ImGui::PushID(i);
                if constexpr (std::is_same_v<T, toy::kit::PhaseTransition>)
                {
                    if (i == focusRoute)
                    {
                        markedRoute = i;
                        markUntil = ImGui::GetTime() + 3.0;
                    }
                    const auto color = i == markedRoute && ImGui::GetTime() < markUntil
                        ? toy::kit::gear::theme::Accent() : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
                    ImGui::TextColored(color, Tr("Transition %d"), i + 1);
                    if (i == focusRoute)
                    {
                        ImGui::SetScrollHereY(.15f);
                        focusRoute = -1;
                    }
                }
                draw(items[i]);
                const bool remove = ImGui::SmallButton(Label("Remove"));
                if (i > 0)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(Label("Move up")))
                    {
                        if constexpr (std::is_same_v<T,toy::kit::PhaseScenario>)
                        {
                            draft.MoveTriggerUp(selected,i);
                        }
                        else
                        {
                            std::swap(items[i],items[i-1]);
                        }
                    }
                }
                ImGui::PopID();
                ImGui::Spacing();
                if (remove)
                {
                    if constexpr (std::is_same_v<T,toy::kit::PhaseScenario>)
                    {
                        draft.RemoveTrigger(selected,i);
                    }
                    else
                    {
                        items.erase(items.begin()+i);
                    }
                    break;
                }
            }
        }
        if (canAdd && ImGui::Button(Label("+ Add")))
        {
            items.push_back(initial);
        }
        ImGui::PopID();
    }

    bool matrix{};

    void PhaseEnvironment(const toy::kit::DefinitionPaths& paths)
    {
        auto& phase = Phases().at(selected);
        ImGui::SeparatorText(Tr("Environment"));
        auto source = [](const char* label, auto& setting, auto initial) {
            const char* choices[] = {Tr("Scene defaults"), Tr("Phase override")};
            int mode = setting ? 1 : 0;
            if (ImGui::Combo(Label(label), &mode, choices, IM_ARRAYSIZE(choices)))
            {
                if (mode)
                {
                    setting = initial;
                }
                else
                {
                    setting.reset();
                }
            }
        };
        source("Weather", phase.weather, toy::WeatherType::CLEAR);
        if (phase.weather)
        {
            const auto& names = toy::kit::WeatherNames;
            int type = static_cast<int>(*phase.weather);
            if (ImGui::Combo(Label("Weather type"), &type, toy::kit::gear::ChoiceText(names).data(), IM_ARRAYSIZE(names)))
            {
                phase.weather = static_cast<toy::WeatherType>(type);
            }
        }
        ImGui::DragFloat(Label("Weather fade seconds"), &phase.weatherFadeSec, .1f, 0.f, 0.f, "%.2f");
        phase.weatherFadeSec = std::max(0.f, phase.weatherFadeSec);
        source("Time of day", phase.time, toy::kit::PhaseTime{});
        if (auto& time = phase.time)
        {
            ImGui::SliderInt(Label("Hour"), &time->hour, 0, 23, "%02d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderInt(Label("Minute"), &time->minute, 0, 59, "%02d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
            ImGui::DragFloat(Label("Blend seconds"), &time->duration, 0.1f, 0.f, 0.f, "%.2f");
            time->duration = std::max(0.f, time->duration);
        }
        source("Screen transition", phase.screen, toy::kit::PhaseScreen{});
        if (auto& screen = phase.screen)
        {
            auto duration = [](const char* label, float& seconds)
            {
                ImGui::DragFloat(Label(label), &seconds, 0.05f, 0.f, 0.f, "%.2f");
                seconds = std::max(0.f, seconds);
            };
            duration("Fade out (s)", screen->fadeOut);
            duration("Black screen (s)", screen->blackout);
            duration("Fade in (s)", screen->fadeIn);
            duration("Hold (s)", screen->hold);
            ImGui::InputText(Label("Chapter title"), &screen->title);
            if (!screen->title.empty())
            {
                ImGui::SliderInt(Label("Font size"), &screen->fontSize, 1, 256);
                ImGui::ColorEdit3(Label("Title color"), screen->color.data());
            }
        }
        source("BGM", phase.bgm, toy::kit::SceneAudioDesc{});
        if (phase.bgm)
        {
            toy::kit::gear::DrawBGMFields(*phase.bgm, paths, tracks, "Stop music when the phase starts.");
        }
    }

    static void ConditionTarget(const toy::kit::EventRegistry& registry,
                                const std::vector<std::string>& objectives,
                                toy::kit::ProgressCondition& condition)
    {
        using Condition = toy::kit::ProgressCondition;
        const auto& keys = registry.ProgressKeys();
        const auto& key = condition.key;
        const bool objective = condition.IsObjective();
        const bool known = objective ? std::ranges::find(objectives, key) != objectives.end() : keys.contains(key);
        std::string preview = key.empty() ? Tr("Select an item") : Tr("Undefined: ") + key;
        if (known)
        {
            preview = objective ? Tr("Objective / ") + key : keys.at(key) + " (" + key + ")";
        }
        if (ImGui::BeginCombo(Label("Condition target"), preview.c_str()))
        {
            if (!keys.empty())
            {
                ImGui::SeparatorText(Tr("Progress key"));
                for (const auto& [id, label] : keys)
                {
                    if (ImGui::Selectable((label + " (" + id + ")").c_str(), !objective && key == id))
                    {
                        if (objective)
                        {
                            condition = {};
                        }
                        condition.key = id;
                    }
                }
            }
            if (!objectives.empty())
            {
                ImGui::SeparatorText(Tr("Objectives (current phase)"));
                ImGui::PushID("objectives");
                for (const auto& id : objectives)
                {
                    if (ImGui::Selectable(id.c_str(), objective && key == id))
                    {
                        condition = {id, objective ? condition.comparison : Condition::Comparison::Set,
                                     0, Condition::Source::Objective};
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (!key.empty() && !known)
        {
            toy::kit::gear::EventProblem(Tr("Missing reference. Select another target or remove the condition."));
        }
    }

    void Transitions(const toy::kit::EventRegistry& registry, const toy::kit::DefinitionPaths& paths)
    {
        const auto ids = Order();
        Pick("Initial",draft.data.initial,ids);
        renamePhase.Draw("Phase ID",selected,[&](const std::string& id) {
            draft.RenamePhase(selected,id);
            Select(id);
        });
        ImGui::SameLine();
        if (ImGui::Button(Label("Delete phase")))
        {
            ImGui::OpenPopup("DeletePhase");
        }
        if (ImGui::BeginPopup("DeletePhase"))
        {
            if (ImGui::Button(Label("Confirm delete")))
            {
                try
                {
                    draft.RemovePhase(selected);
                    Select(ids.front());
                }
                catch (const std::exception& e) { problem = e.what(); }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (!problem.empty())
        {
            ImGui::TextWrapped("%s",problem.c_str());
        }
        ImGui::PushID(selected.c_str());
        auto& phase = Phases().at(selected);
        auto names = toy::kit::kPhaseTypeNames;
        for (auto& name : names)
        {
            name = Tr(std::string_view(name) == "Gameplay" ? "Gameplay##Phase" : name);
        }
        int type = static_cast<int>(phase.type);
        if (ImGui::Combo(Label("Phase type"), &type, names.data(), static_cast<int>(names.size())))
        {
            phase.type = static_cast<toy::kit::PhaseType>(type);
        }
        PhaseEnvironment(paths);
        std::vector<std::string> objectives;
        for (const auto& route : phase.transitions)
        {
            if (!route.objective.empty() && std::ranges::find(objectives, route.objective) == objectives.end())
            {
                objectives.push_back(route.objective);
            }
        }
        Items(phase.transitions,"transitions","Transitions",{ids.front(),{}},[&](auto& item) {
            ImGui::InputText(Label("Objective ID (all required)"), &item.objective);
            ImGui::InputText(Label("Once spawner (optional)"), &item.spawner);
            toy::kit::gear::EditEventFilter(registry,item.when,toy::kit::EventUse::PhaseTransition);
            if (item.when.event == "Scenario.Finished" || !item.afterCut.empty())
            {
                ImGui::InputText(Label("After cut ID (optional)"), &item.afterCut);
            }
            if (item.when.event == "Item.Collected" && !draft.placements.dropPools.empty() &&
                ImGui::BeginCombo(Label("Drop conditions"), Tr("Use a definition")))
            {
                if (ImGui::Selectable(Label("Any source")))
                {
                    item.when.filter.erase("dropId");
                }
                for (const auto& pool : draft.placements.dropPools)
                {
                    auto spec = draft.placements.interactions.find(pool.object);
                    if (spec != draft.placements.interactions.end() && ImGui::Selectable(pool.id.c_str()))
                    {
                        item.when.filter["itemId"] = spec->second.itemId;
                        item.when.filter["dropId"] = pool.id;
                        item.when.count = static_cast<int>(pool.count);
                    }
                }
                ImGui::EndCombo();
            }
            if ((item.objective.empty() && item.afterCut.empty()) || !item.conditions.empty())
            {
                if (!item.conditions.empty())
                {
                    ImGui::Checkbox(Label("Match any condition (uncheck to require all)"), &item.matchAny);
                }
                const bool hasTargets = !registry.ProgressKeys().empty() || !objectives.empty();
                Items(item.conditions, "progress", "Progress conditions", {}, [&](auto& condition)
                {
                    ConditionTarget(registry, objectives, condition);
                    if (condition.IsObjective())
                    {
                        using Comparison = toy::kit::ProgressCondition::Comparison;
                        int state = condition.comparison == Comparison::Set ? 0 : 1;
                        if (ImGui::Combo(Label("Completion status"), &state, toy::kit::gear::Items("Complete\0Incomplete\0")))
                        {
                            condition.comparison = state == 0 ? Comparison::Set : Comparison::Unset;
                        }
                        return;
                    }
                    int op = static_cast<int>(condition.comparison);
                    if (ImGui::Combo(Label("Comparison"), &op, toy::kit::gear::Items("Equal\0Not equal\0At least\0At most\0On\0Off\0")))
                    {
                        condition.comparison = static_cast<toy::kit::ProgressCondition::Comparison>(op);
                    }
                    if (op < static_cast<int>(toy::kit::ProgressCondition::Comparison::Set))
                    {
                        ImGui::InputInt(Label("Value"), &condition.value);
                    }
                }, hasTargets);
                if (!hasTargets)
                {
                    ImGui::TextDisabled("%s", Tr("Define a progress key or an objective for this phase."));
                }
                if (item.conditions.empty())
                {
                    item.matchAny = false;
                }
            }
            Pick("Next",item.next,ids);
        });
        ImGui::PopID();
    }

    void ScenarioTriggers(const std::vector<Entry>& entries)
    {
        ImGui::PushID(selected.c_str());
        auto& phase = Phases().at(selected);
        std::vector<std::string> targets;
        const auto objectType = [this](const std::string& id)
        {
            const auto& types = draft.placements.objectTypes;
            return types.contains(id) ? types.at(id) : std::string{};
        };
        for (auto it = phase.interactions.begin(); it != phase.interactions.end();)
        {
            if (draft.placements.interactions.contains(it->first) &&
                phase.CanConfigureInteraction(it->first, objectType(it->first)))
            {
                ++it;
                continue;
            }
            ImGui::PushID(it->first.c_str());
            ImGui::TextWrapped("%s / %s", it->first.c_str(), Tr("Configure an NPC interaction first."));
            if (ImGui::SmallButton(Label("Remove reference")))
            {
                it = phase.interactions.erase(it);
            }
            else
            {
                ++it;
            }
            ImGui::PopID();
        }
        for (const auto& [id, spec] : draft.placements.interactions)
        {
            const auto type = objectType(id);
            if (!phase.CanConfigureInteraction(id, type))
            {
                continue;
            }
            if (type.empty() && !spec.IsCollect() && phase.Present(id))
            {
                targets.push_back(id);
            }
            ImGui::PushID(id.c_str());
            bool enabled = phase.InteractionEnabled(id, spec, type);
            if (ImGui::Checkbox(id.c_str(), &enabled))
            {
                phase.SetInteractionEnabled(id, spec, enabled, type);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s / %s", spec.prompt.c_str(), spec.signal.c_str());
            ImGui::PopID();
        }
        const auto npc = targets.empty() ? std::string{} : targets.front();
        std::vector<std::string> scenarios;
        for (const auto& entry : entries)
        {
            if (entry.error.empty())
            {
                scenarios.push_back(entry.id);
            }
        }
        Items(phase.events,"events","Scenario triggers",
              {npc,scenarios.empty() ? "" : scenarios.front()},[&](auto& item) {
            const bool automatic = item.startDelay.has_value();
            if (ImGui::BeginCombo(Label("Start condition"), Tr(automatic ? "Phase start" : "Scene Slot")))
            {
                if (ImGui::Selectable(Tr("Scene Slot"), !automatic) && automatic)
                {
                    item = {npc,item.scenario};
                }
                const bool alreadySet = std::ranges::any_of(phase.events, [](const auto& row) {
                    return row.startDelay.has_value();
                });
                ImGui::BeginDisabled(!automatic && alreadySet);
                if (ImGui::Selectable(Tr("Phase start"), automatic) && !automatic)
                {
                    toy::kit::PhaseScenario start;
                    start.scenario = item.scenario;
                    start.startDelay = 0.f;
                    item = std::move(start);
                }
                ImGui::EndDisabled();
                ImGui::EndCombo();
            }
            if (item.startDelay)
            {
                if (ImGui::InputFloat(Label("Start delay (s)"), &*item.startDelay))
                {
                    *item.startDelay = std::max(0.f, *item.startDelay);
                }
            }
            else
            {
                Pick("NPC", item.target, targets);
                auto it = draft.placements.interactions.find(item.target);
                if (it == draft.placements.interactions.end())
                {
                    ImGui::TextWrapped("%s", Tr("Configure an NPC interaction first."));
                    return;
                }
                const auto& base = it->second;
                ImGui::TextDisabled("%s → StartScenario", item.signal.c_str());
                ImGui::InputText(Label("Player role"), &item.playerRole);
                if (!phase.InteractionEnabled(item.target, base))
                {
                    ImGui::TextDisabled("%s", Tr("Disabled"));
                }
            }
            Pick("Scenario",item.scenario,scenarios);
            if (ImGui::SmallButton(Label("Open scenario")))
            {
                openEvent = item.scenario;
            }
        });
        ImGui::PopID();
    }
};
} // namespace flow_designer
