#pragma once

#include "Document.h"
#include "KitPhase/PhaseDesc.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>

namespace scenario_designer {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct PhaseEditor
{
    PhaseDraft draft;
    std::string selected, rename, openEvent, problem;
    std::vector<fs::path> scenes;
    bool focus = false;

    void ScanScenes(const fs::path& root)
    {
        scenes.clear();
        std::error_code ec;
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->is_directory(ec) && !it->is_symlink(ec))
            {
                scenes.push_back(it->path());
            }
        }
        std::sort(scenes.begin(), scenes.end());
    }

    void Select(std::string id)
    {
        selected = rename = std::move(id);
        problem.clear();
    }

    void Open(const fs::path& scene)
    {
        draft.Open(scene);
        Select(draft.data.at("initial").get<std::string>());
        focus = true;
    }

    Json& Phases() { return draft.data.at("phases"); }

    void Add()
    {
        int index = 1;
        std::string id;
        do
        {
            id = "Phase" + std::to_string(index++);
        } while (Phases().contains(id));
        Phases()[id] = Json::object();
        Select(id);
        focus = true;
    }

    // 初期フェーズから到達する順に並べ、未接続のフェーズも末尾に表示する。
    std::vector<std::string> Order()
    {
        std::vector<std::string> ids{draft.data.at("initial").get<std::string>()};
        auto append = [&](const std::string& id) {
            if (std::find(ids.begin(), ids.end(), id) == ids.end())
            {
                ids.push_back(id);
            }
        };
        for (size_t i = 0; i < ids.size(); ++i)
        {
            const auto& phase = Phases().at(ids[i]);
            if (phase.contains("transitions"))
            {
                for (const auto& route : phase.at("transitions"))
                {
                    append(route.at("next").get<std::string>());
                }
            }
        }
        for (const auto& [id, phase] : Phases().items())
        {
            append(id);
        }
        return ids;
    }

    void Graph()
    {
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
            y += 72 + line * (1 + phase.value("transitions", Json::array()).size());
        }
        for (const auto& id : ids)
        {
            const auto& phase = Phases().at(id);
            const auto routes = phase.value("transitions", Json::array());
            const float top = centers.at(id) - 16;
            const float height = 42 + line * (1 + routes.size());
            const bool active = selected == id;
            const auto accent = active ? IM_COL32(85,224,189,255) : IM_COL32(116,149,184,255);
            ImGui::PushID(id.c_str());
            ImGui::SetCursorScreenPos({x, top});
            if (ImGui::InvisibleButton("card", {width, height}))
            {
                Select(id);
            }
            if (focus && active)
            {
                ImGui::SetScrollHereY(.4f);
                focus = false;
            }
            draw->AddRectFilled({x,top},{x+width,top+height},ImGui::IsItemHovered() ?
                IM_COL32(44,62,77,255) : IM_COL32(31,42,56,255), 7);
            draw->AddRect({x,top},{x+width,top+height},accent,7);
            draw->PushClipRect({x+4,top},{x+width-4,top+height},true);
            const auto title = (id == ids.front() ? std::string(Tr("Initial")) + "  /  " : "") + id;
            draw->AddText({x+12,top+9},accent,title.c_str());
            const auto summary = std::string(Tr("Enemy spawners")) + "  " + std::to_string(phase.value("spawners",Json::object()).size())
                + "     " + Tr("Events") + "  " + std::to_string(phase.value("events",Json::array()).size());
            draw->AddText({x+12,top+12+line},IM_COL32(168,185,204,255),summary.c_str());
            draw->PopClipRect();
            float row = top + 20 + 2*line;
            for (const auto& route : routes)
            {
                const auto to = route.at("next").get<std::string>();
                const auto condition = route.contains("signal") ? route.at("signal").get<std::string>() :
                    std::string(Tr("Enemy defeats")) + " " + route.at("enemyDefeats").dump();
                draw->PushClipRect({x+4,top},{x+width-4,top+height},true);
                draw->AddText({x+12,row},IM_COL32(234,212,151,255),(condition+"  ->  "+to).c_str());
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
    }

    static void Pick(const char* label, Json& field, const std::vector<std::string>& ids)
    {
        const auto current = field.get<std::string>();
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

    template<class Draw>
    void Items(Json& phase, const char* key, const char* label, const Json& initial, Draw draw)
    {
        ImGui::PushID(key);
        ImGui::SeparatorText(Tr(label));
        if (phase.contains(key))
        {
            auto& items = phase.at(key);
            for (int i = 0; i < static_cast<int>(items.size()); ++i)
            {
                ImGui::PushID(i);
                draw(items[i]);
                const bool remove = ImGui::SmallButton(Label("Remove"));
                if (i > 0)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(Label("Move up")))
                    {
                        std::swap(items[i],items[i-1]);
                    }
                }
                ImGui::PopID();
                ImGui::Spacing();
                if (remove)
                {
                    items.erase(items.begin()+i);
                    break;
                }
            }
        }
        if (ImGui::Button(Label("+ Add")))
        {
            phase[key].push_back(initial);
        }
        ImGui::PopID();
    }

    bool matrix = false;

    // 未指定のセルは表示するだけで JSON に書き込まない。
    void Cell(Json& phase, bool enemy, const std::string& id)
    {
        const char* key = enemy ? "spawners" : "npcs";
        const char* fallback = enemy ? "Inactive" : "Absent";
        const auto current = phase.contains(key) ? phase.at(key).value(id, fallback) : std::string(fallback);
        const auto color = current == "Paused" ? ImVec4(.53f,.35f,.11f,1) :
            current == "Once" ? ImVec4(.36f,.26f,.58f,1) :
            current == fallback ? ImVec4(.19f,.23f,.29f,1) : ImVec4(.09f,.39f,.32f,1);
        ImGui::PushID(key);
        ImGui::PushID(id.c_str());
        ImGui::PushStyleColor(ImGuiCol_FrameBg,color);
        ImGui::SetNextItemWidth(-1);
        auto caption = [](const std::string& state) {
            if (state == "Inactive") return Tr("Inactive##Phase");
            if (state == "Active") return Tr("Active##Phase");
            return Tr(state.c_str());
        };
        if (ImGui::BeginCombo("##state",caption(current)))
        {
            auto options = [&](const auto& states) {
                for (const auto& [choice, state] : states)
                {
                    if (ImGui::Selectable(caption(choice),current == choice))
                    {
                        PhaseDraft::SetState(phase,enemy,id,choice);
                    }
                }
            };
            if (enemy) options(toy::kit::SpawnerStates);
            else options(toy::kit::NPCStates);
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
                    ImGui::TextColored({1,.65f,.4f,1}, "%s / %s / %s", name.c_str(),
                                       Tr(enemy ? "Unknown spawner" : "Unknown NPC"), id.c_str());
                    if (ImGui::SmallButton(Label("Remove reference")))
                    {
                        PhaseDraft::SetState(phase, enemy, id, enemy ? "Inactive" : "Absent");
                    }
                    ImGui::PopID();
                    ImGui::PopID();
                    ImGui::PopID();
                }
            }
        }
        if (!draft.missingIDs && draft.spawners.empty() && draft.npcs.empty())
        {
            ImGui::TextWrapped("%s",Tr("No spawners or NPCs in Layout.json."));
            return;
        }
        if (draft.missingIDs)
        {
            ImGui::TextWrapped("%s",Tr("Set Spawner ID and NPC Target ID in Layout Designer before saving."));
        }
        const auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInner |
            ImGuiTableFlags_Resizable | (full ? ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY : 0);
        if (!ImGui::BeginTable("SpawnStates",static_cast<int>(columns.size()+1),flags)) return;
        ImGui::TableSetupColumn(Tr("Placement ID"),ImGuiTableColumnFlags_WidthFixed,full ? 205.f : 130.f);
        for (const auto& name : columns)
        {
            ImGui::TableSetupColumn(name.c_str(),full ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch,
                                    full ? std::max(155.f,ImGui::CalcTextSize(name.c_str()).x+28) : 1.f);
        }
        if (full) ImGui::TableSetupScrollFreeze(1,1);
        ImGui::TableHeadersRow();
        for (bool enemy : {true,false})
        {
            const auto& ids = enemy ? draft.spawners : draft.npcs;
            if (ids.empty()) continue;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored({.4f,.9f,.75f,1},"%s",Tr(enemy ? "Enemy spawners" : "NPC"));
            for (const auto& id : ids)
            {
                if (id.empty()) continue;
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
        States(Order(),true);
    }

    void Inspector(const std::vector<Entry>& entries)
    {
        const auto ids = Order();
        Pick("Initial",draft.data.at("initial"),ids);
        ImGui::InputText(Label("Phase ID"),&rename);
        if (ImGui::Button(Label("Rename")))
        {
            try
            {
                draft.Rename(selected,rename);
                Select(rename);
            }
            catch (const std::exception& e) { problem = e.what(); }
        }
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
                    draft.Remove(selected);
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
        Items(phase,"transitions","Transitions",{{"signal","Next"},{"next",ids.front()}},[&](Json& item) {
            bool kills = item.contains("enemyDefeats");
            if (ImGui::Checkbox(Label("Enemy defeats"),&kills))
            {
                item.erase(kills ? "signal" : "enemyDefeats");
                if (kills) item["enemyDefeats"] = 10;
                else item["signal"] = "Next";
            }
            if (kills)
            {
                int count = item.at("enemyDefeats").get<int>();
                if (ImGui::InputInt(Label("Count"),&count))
                {
                    item["enemyDefeats"] = std::max(1,count);
                }
            }
            else
            {
                ImGui::InputText(Label("Signal"),&item.at("signal").get_ref<std::string&>());
            }
            Pick("Next",item.at("next"),ids);
        });
        const auto npc = draft.npcs.empty() ? std::string{} : draft.npcs.front();
        ImGui::SeparatorText(Tr("Spawn states"));
        States({selected},false);
        std::vector<std::string> scenarios;
        for (const auto& entry : entries)
        {
            if (entry.error.empty()) scenarios.push_back(entry.id);
        }
        Items(phase,"events","Talk events",{{"trigger","Talk"},{"target",npc},{"playerRole","Player"},
            {"scenario",scenarios.empty() ? "" : scenarios.front()},{"prompt",Tr("Talk")}},[&](Json& item) {
            Pick("NPC",item.at("target"),draft.npcs);
            Pick("Scenario",item.at("scenario"),scenarios);
            if (ImGui::SmallButton(Label("Open event")))
            {
                openEvent = item.at("scenario").get<std::string>();
            }
            ImGui::InputText(Label("Player role"),&item.at("playerRole").get_ref<std::string&>());
            ImGui::InputText(Label("Prompt"),&item.at("prompt").get_ref<std::string&>());
            float radius = item.value("radius",2.f);
            if (ImGui::InputFloat(Label("Radius"),&radius)) item["radius"] = std::max(.01f,radius);
            bool grounded = item.value("requireGrounded",false);
            if (ImGui::Checkbox(Label("Require grounded"),&grounded)) item["requireGrounded"] = grounded;
        });
        ImGui::PopID();
    }
};
} // namespace scenario_designer
