#pragma once

#include "Document.h"
#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include <imgui.h>

namespace flow_designer
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct PhaseStateTable
{
    PhaseDraft& draft;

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
            auto& phase = draft.data.phases.at(name);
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
                    Cell(draft.data.phases.at(name),enemy,id);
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
        States(draft.data.ProgressionOrder(), true);
    }
};
}
