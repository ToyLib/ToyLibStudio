#pragma once

#include "GearUI/Theme.h"
#include "GearUI/BGMFields.h"
#include "Document.h"
#include "RenameDialog.h"
#include "KitCore/DefinitionPaths.h"
#include "../EventFilterEditor.h"
#include "KitPhase/PhaseDesc.h"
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

    // 初期フェーズから到達する順に並べ、未接続のフェーズも末尾に表示する。
    std::vector<std::string> Order()
    {
        std::vector<std::string> ids{draft.data.initial};
        auto append = [&](const std::string& id) {
            if (std::find(ids.begin(), ids.end(), id) == ids.end())
            {
                ids.push_back(id);
            }
        };
        for (size_t i = 0; i < ids.size(); ++i)
        {
            const auto& phase = Phases().at(ids[i]);
            for (const auto& route : phase.transitions)
            {
                append(route.next);
            }
        }
        for (const auto& [id, phase] : Phases())
        {
            append(id);
        }
        return ids;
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
        std::map<std::string, float> centers;
        for (const auto& id : ids)
        {
            const auto& phase = Phases().at(id);
            centers[id] = y + 16;
            y += 72 + line * (1 + phase.transitions.size());
        }
        for (const auto& id : ids)
        {
            const auto& phase = Phases().at(id);
            const auto& routes = phase.transitions;
            const float top = centers.at(id) - 16;
            const float height = 42 + line * (1 + routes.size());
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
                draw->PopClipRect();
                const float end = centers.at(to);
                const float side = end > row ? 1.f : -1.f;
                const float edge = side > 0 ? x + width : x;
                const float bend = edge + side * (active ? 42.f : 26.f);
                draw->AddBezierCubic({edge,row+7},{bend,row+7},{bend,end},{edge,end},accent,active ? 2.f : 1.f);
                draw->AddTriangleFilled({edge,end},{edge+side*8,end-4},{edge+side*8,end+4},accent);
                row += line;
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
    void Items(std::vector<T>& items, const char* key, const char* label, const T& initial, Draw draw)
    {
        ImGui::PushID(key);
        ImGui::SeparatorText(Tr(label));
        if (!items.empty())
        {
            for (int i = 0; i < static_cast<int>(items.size()); ++i)
            {
                ImGui::PushID(i);
                if (i == focusRoute && std::string_view(key) == "transitions")
                {
                    ImGui::SetScrollHereY(.15f);
                    focusRoute = -1;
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
        if (ImGui::Button(Label("+ Add")))
        {
            items.push_back(initial);
        }
        ImGui::PopID();
    }

    bool matrix{};

    // 未指定のセルは表示するだけで JSON に書き込まない。
    void Cell(toy::kit::PhaseDefinition& phase, bool enemy, const std::string& id)
    {
        const char* key = enemy ? "spawners" : "npcs";
        const char* fallback = enemy ? "Inactive" : "Absent";
        std::string current = fallback;
        if (enemy)
        {
            for (const auto& [name, state] : toy::kit::SpawnerStates)
            {
                if (phase.Spawner(id) == state)
                {
                    current = name;
                }
            }
        }
        else if (phase.npcs.contains(id) && phase.npcs.at(id) == toy::kit::NPCState::ExitStage)
        {
            current = "ExitStage";
        }
        else if (phase.Present(id))
        {
            current = "Present";
        }
        const auto color = toy::kit::gear::theme::IsLight() ?
            (current == "Paused" ? ImVec4(1,.89f,.68f,1) :
             current == "Once" ? ImVec4(.87f,.81f,1,1) :
             current == fallback ? ImVec4(.89f,.92f,.95f,1) : ImVec4(.71f,.91f,.85f,1)) :
            current == "Paused" ? ImVec4(.53f,.35f,.11f,1) :
            current == "Once" ? ImVec4(.36f,.26f,.58f,1) :
            current == fallback ? ImVec4(.19f,.23f,.29f,1) : ImVec4(.09f,.39f,.32f,1);
        ImGui::PushID(key);
        ImGui::PushID(id.c_str());
        ImGui::PushStyleColor(ImGuiCol_FrameBg,color);
        ImGui::SetNextItemWidth(-1);
        auto caption = [](const std::string& state) {
            if (state == "Inactive")
            {
                return Tr("Inactive##Phase");
            }
            if (state == "Active")
            {
                return Tr("Active##Phase");
            }
            return Tr(state.c_str());
        };
        if (ImGui::BeginCombo("##state",caption(current)))
        {
            auto options = [&](const auto& states) {
                for (const auto& [choice, state] : states)
                {
                    if (ImGui::Selectable(caption(choice),current == choice))
                    {
                        phase.SetState(id,state);
                    }
                }
            };
            if (enemy)
            {
                options(toy::kit::SpawnerStates);
            }
            else
            {
                options(toy::kit::NPCStates);
            }
            ImGui::EndCombo();
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
        ImGui::PopID();
    }

    void States(const std::vector<std::string>& columns, bool full)
    {
        // Layout 側で改名・削除した ID も明示的に修正できるようにする。
        for (const auto& name : columns)
        {
            auto& phase = Phases().at(name);
            for (bool enemy : {true, false})
            {
                for (const auto& id : draft.UnknownTargets(phase, enemy))
                {
                    ImGui::PushID(name.c_str());
                    ImGui::PushID(enemy ? "spawners" : "npcs");
                    ImGui::PushID(id.c_str());
                    ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s / %s / %s", name.c_str(),
                                       Tr(enemy ? "Unknown spawner" : "Unknown NPC"), id.c_str());
                    if (ImGui::SmallButton(Label("Remove reference")))
                    {
                        if (enemy)
                        {
                            phase.SetState(id, toy::kit::SpawnerState::Inactive);
                        }
                        else
                        {
                            phase.SetState(id, toy::kit::NPCState::Absent);
                        }
                    }
                    ImGui::PopID();
                    ImGui::PopID();
                    ImGui::PopID();
                }
            }
        }
        if (!draft.placements.missingIDs && draft.placements.spawners.empty() && draft.placements.npcs.empty())
        {
            ImGui::TextWrapped("%s",Tr("No spawners or NPCs in Layout.json."));
            return;
        }
        if (draft.placements.missingIDs)
        {
            ImGui::TextWrapped("%s",Tr("Set Spawner ID and NPC Target ID in Layout Designer before saving."));
        }
        const auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInner |
            ImGuiTableFlags_Resizable | (full ? ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY : 0);
        if (!ImGui::BeginTable("SpawnStates",static_cast<int>(columns.size()+1),flags))
        {
            return;
        }
        ImGui::TableSetupColumn(Tr("Placement ID"),ImGuiTableColumnFlags_WidthFixed,full ? 205.f : 130.f);
        for (const auto& name : columns)
        {
            ImGui::TableSetupColumn(name.c_str(),full ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch,
                                    full ? std::max(155.f,ImGui::CalcTextSize(name.c_str()).x+28) : 1.f);
        }
        if (full)
        {
            ImGui::TableSetupScrollFreeze(1,1);
        }
        ImGui::TableHeadersRow();
        for (bool enemy : {true,false})
        {
            const auto& ids = enemy ? draft.placements.spawners : draft.placements.npcs;
            if (ids.empty())
            {
                continue;
            }
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(toy::kit::gear::theme::Accent(),"%s",Tr(enemy ? "Enemy spawners" : "NPC"));
            for (const auto& id : ids)
            {
                if (id.empty())
                {
                    continue;
                }
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(id.c_str());
                for (const auto& name : columns)
                {
                    ImGui::TableNextColumn();
                    ImGui::PushID(name.c_str());
                    Cell(Phases().at(name),enemy,id);
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndTable();
    }

    void Matrix()
    {
        ImGui::TextWrapped("%s",Tr("Paused keeps living enemies. Inactive removes them. Once fills each slot once."));
        ImGui::TextWrapped("%s",Tr("ExitStage sends Character.ExitRequested. Connect it to ToyKit.ExitStage in the StateGraph."));
        States(Order(),true);
    }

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
            if (ImGui::Combo(Label("Weather type"), &type, names, IM_ARRAYSIZE(names)))
            {
                phase.weather = static_cast<toy::WeatherType>(type);
            }
        }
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
        PhaseEnvironment(paths);
        Items(phase.transitions,"transitions","Transitions",{ids.front(),{}},[&](auto& item) {
            ImGui::InputText(Label("Objective ID (all required)"), &item.objective);
            ImGui::InputText(Label("Once spawner (optional)"), &item.spawner);
            toy::kit::gear::EditEventFilter(registry,item.when,toy::kit::EventUse::PhaseTransition);
            if (item.when.event == "Scenario.Finished" || !item.afterCut.empty())
            {
                ImGui::InputText(Label("After cut ID (optional)"), &item.afterCut);
            }
            if (item.when.event == "Item.Collected" && !draft.placements.dropPools.empty() &&
                ImGui::BeginCombo("ドロップ条件", "定義から設定"))
            {
                if (ImGui::Selectable("発生元を限定しない"))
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
