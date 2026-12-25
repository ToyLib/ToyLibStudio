#pragma once
#include "GearUI/Theme.h"
#include "Project.h"
#include <imgui.h>

namespace character_designer {

// The source order is also the Agent's rule priority. Never sort the graph for display.
inline bool ConnectStates(rt::StateGraph& graph, const std::string& from, const std::string& to,
                          const std::string& condition, rt::TransitionTrigger trigger = rt::TransitionTrigger::Condition)
{
    auto exists = [&](const auto& id) {
        return std::ranges::any_of(graph.states, [&](const auto& s){ return s.id == id; });
    };
    if (from == to || !exists(from) || !exists(to) || condition.empty())
    {
        return false;
    }
    for (const auto& r : graph.transitions)
    {
        if (r.from == from && r.trigger == trigger && r.name == condition)
        {
            return false;
        }
    }
    graph.transitions.push_back({from, to, condition, rt::Operation::Change, trigger});
    return true;
}

inline int DrawGraph(const rt::StateGraph& graph, const std::string& current,
                     const std::string& previous = {}, const std::string& reason = {},
                     float viewportHeight = 0.f)
{
    const float line = ImGui::GetTextLineHeight(), row = line * 4, pad = line * 2.5f;
    const float width = std::max(230.f, ImGui::GetContentRegionAvail().x - 20);
    const float height = row * graph.states.size();
    int clicked = -1;
    ImGui::BeginChild("State graph", {0, viewportHeight > 0 ? viewportHeight : std::min(height + 8, line * 15)}, ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_HorizontalScrollbar);
    const auto origin = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    const auto palette = toy::kit::gear::theme::Graph();
    const auto accent = palette.accent;
    auto index = [&](const std::string& id) {
        for (int i = 0; i < int(graph.states.size()); ++i)
        {
            if (graph.states[i].id == id)
            {
                return i;
            }
        }
        return -1;
    };
    const float left = origin.x + pad, right = origin.x + width - pad;
    int number = 0;
    for (const auto& link : graph.transitions)
    {
        ++number;
        int a = index(link.from), b = index(link.to);
        if (a < 0 || b < 0 || a == b)
        {
            continue; // wildcard and Pop are listed below
        }
        const float sign = a < b ? 1.f : -1.f;
        float edge = a < b ? right : left;
        float rail = edge + sign * (12 + (number % 4) * 5);
        float y = origin.y + row * a + line, end = origin.y + row * b + line * 2;
        const bool active = previous == link.from && current == link.to && reason == link.name;
        auto color = active ? accent : palette.border;
        const ImVec2 path[]{{edge,y},{rail,y},{rail,end},{edge,end}};
        draw->AddPolyline(path, 4, color, active ? 3.f : 1.5f);
        draw->AddTriangleFilled({edge,end},{edge+sign*7,end-4},{edge+sign*7,end+4},color);
        draw->AddText({rail + (sign > 0 ? 1 : -9),y-line},color,std::to_string(number).c_str());
    }
    for (int i = 0; i < int(graph.states.size()); ++i)
    {
        const auto& s = graph.states[i];
        const float y = origin.y + row * i + 2;
        ImVec2 min{left,y}, max{right,y + 3*line};
        ImGui::SetCursorScreenPos(min);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("node", {right-left,3*line}))
        {
            clicked = i;
        }
        const bool focus = s.id == current;
        const auto fill = focus ? palette.selected : palette.node;
        draw->AddRectFilled(min,max,fill,6);
        draw->AddRect(min,max,ImGui::IsItemHovered() ? palette.text : focus ? accent : palette.border,6);
        draw->PushClipRect(min,max,true);
        const std::string name = (graph.initial == s.id ? "Start   /   " : "") + s.id;
        draw->AddText({left+9,y+line*.32f},palette.text,name.c_str());
        const auto detail = s.implementation + "   " + s.behavior;
        draw->AddText({left+9,y+line*1.55f},palette.detail,detail.c_str());
        draw->PopClipRect();
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s\n%s",name.c_str(),detail.c_str());
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    number = 0;
    constexpr const char* operations[]{"Change","Push","Pop","Reset"};
    for (const auto& r : graph.transitions)
    {
        bool active = !previous.empty() && (r.from == previous || r.from == "*") &&
                      (r.to == current || r.operation == rt::Operation::Pop) && reason == r.name;
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, accent);
        }
        ImGui::TextWrapped("%d   %s  >  %s   %s  /  %s", ++number, r.from.c_str(),
            r.operation == rt::Operation::Pop ? "Resume" : r.to.c_str(), operations[int(r.operation)], r.name.c_str());
        if (active)
        {
            ImGui::PopStyleColor();
        }
    }
    return clicked;
}
}
