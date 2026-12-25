#pragma once
#include "KitCore/FlowProject.h"
#include "KitEvent/EventDocument.h"
#include "../Common/EventPanel.h"
#include "SceneFolders.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <optional>
#include <cmath>
#include "GearUI/EditorUI.h"

#include "GearUI/Text.h"

namespace flow_designer {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;
using toy::kit::FlowDocument;
using studio::Utf8;
namespace fs = std::filesystem;

inline bool SaveShortcut()
{
    return !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
           ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false);
}

struct FlowEditor
{
    studio::Project& project;
    toy::kit::gear::EventPanel& eventPanel;
    bool reload = false;
    FlowDocument flow;
    SceneFolders folders;
    std::optional<FlowDocument> original;
    std::string selected, newID, status;
    bool loaded = false, moving = false, panning = false;
    int connecting = -1, focusRoute = -1;
    std::string openScene;
    ImVec2 pan{};
    ImVec2 lastPan{}, canvasOffset{}, manualExtent{};
    bool resetScroll = true;
    static constexpr float nodeWidth = 185, rowHeight = 29, headerHeight = 36;

    fs::path File() const { return project.game / "KitGear/GameFlow.json"; }

    void RefreshFolders()
    {
        try
        {
            folders.Refresh(project.game);
            status.clear();
        }
        catch (const std::exception& e)
        {
            status = e.what();
        }
    }

    void Open()
    {
        original.reset();
        flow = {};
        pan = {};
        resetScroll = true;
        selected.clear();
        openScene.clear();
        newID.clear();
        folders = {};
        RefreshFolders();
        loaded = moving = panning = false;
        connecting = focusRoute = -1;
        try
        {
            if (fs::exists(File()))
            {
                flow = toy::kit::ReadFlowDocument(File());
                original = flow;
            }
            else
            {
                int i = 0;
                for (const auto& id : folders.ids)
                {
                    flow.AddScene(id, 35 + (i % 3) * 245, 35 + (i / 3) * 160);
                    ++i;
                }
                if (status.empty())
                {
                    status = Tr("New flow. Check scene IDs and choose the start scene before saving.");
                }
            }
            selected = flow.initial;
            loaded = true;
        }
        catch (const std::exception& e)
        {
            status = e.what();
        }
    }

    bool Dirty() const { return loaded && (!original || flow != *original); }

    void AddScene(std::string id)
    {
        float bottom = 35;
        for (const auto& [name, node] : flow.scenes)
        {
            bottom = std::max(bottom, node.y + 75.f + 29.f * static_cast<float>(node.routes.size()));
        }
        flow.AddScene(id, 35, bottom);
        pan = {10, 60.f - bottom};
        selected = id;
        newID.clear();
        status.clear();
    }

    // 選択したシーンや遷移の設定を編集し、図と共有している定義に反映する。
    void Inspector()
    {
        ImGui::TextDisabled("%s", Tr("SCENES"));
        for (const auto& [id, node] : flow.scenes)
        {
            if (ImGui::Selectable((id + (id == flow.initial ? Tr("    START") : "")).c_str(), selected == id))
            {
                selected = id;
                pan = {45 - node.x, 60 - node.y};
            }
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("AVAILABLE SCENES"));
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh")))
        {
            RefreshFolders();
        }
        for (const auto& id : folders.Candidates(flow))
        {
            if (ImGui::Selectable(("+ " + id).c_str()))
            {
                AddScene(id);
                break;
            }
        }
        ImGui::InputTextWithHint("##id", Tr("Registered scene ID"), &newID);
        ImGui::BeginDisabled(!flow.CanAddScene(newID));
        if (ImGui::Button(Label("Add scene")))
        {
            AddScene(newID);
        }
        ImGui::EndDisabled();
        if (selected.empty())
        {
            return;
        }
        ImGui::Separator();
        ImGui::TextColored({.4f,.9f,.75f,1}, "%s", selected.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(toy::kit::gear::Label("Phases"))) openScene = selected;
        if (ImGui::RadioButton(Label("Start scene"), selected == flow.initial))
        {
            flow.initial = selected;
            status.clear();
        }
        auto& routes = flow.scenes.at(selected).routes;
        for (int i = 0; i < static_cast<int>(routes.size()); ++i)
        {
            ImGui::PushID(i);
            ImGui::Separator();
            if (i == focusRoute)
            {
                ImGui::SetScrollHereY(.15f);
                focusRoute = -1;
            }
            auto& r = routes[i];
            if (toy::kit::gear::EditEventFilter(eventPanel.Registry(),r.when,toy::kit::EventUse::SceneTransition))
            {
                status.clear();
            }
            if (ImGui::BeginCombo(Label("To"), r.target.empty() ? Tr("Choose scene") : r.target.c_str()))
            {
                for (const auto& [id, node] : flow.scenes)
                {
                    if (ImGui::Selectable(id.c_str(), r.target == id))
                    {
                        r.target = id;
                        status.clear();
                    }
                }
                ImGui::EndCombo();
            }
            if (toy::kit::gear::editor::DangerButton(Label("Remove route"), {}, true))
            {
                routes.erase(routes.begin() + i);
                status.clear();
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (ImGui::Button(Label("+ Event")))
        {
            routes.emplace_back();
            status.clear();
        }
        ImGui::Separator();
        if (toy::kit::gear::editor::DangerButton(Label("Remove scene...")))
        {
            ImGui::OpenPopup("Remove scene");
        }
        if (ImGui::BeginPopup("Remove scene"))
        {
            if (toy::kit::gear::editor::DangerButton(Label("Delete node and its routes")))
            {
                flow.RemoveScene(selected);
                selected.clear();
                openScene.clear();
                status.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // 負の座標も含めてスクロール領域を決める。表示位置はノード座標に書き戻さない。
    void DrawCanvas()
    {
        constexpr float margin = 32;
        ImVec2 offset{std::max(0.f,pan.x),std::max(0.f,pan.y)};
        ImVec2 extent{1,1};
        for (const auto& [id,node] : flow.scenes)
        {
            offset.x = std::max(offset.x,margin-node.x);
            offset.y = std::max(offset.y,margin-node.y);
            extent.x = std::max(extent.x,node.x+nodeWidth+margin);
            extent.y = std::max(extent.y,node.y+headerHeight+rowHeight*node.routes.size()+margin);
        }
        // 背景ドラッグやフォーカス移動で指定した位置まで余白を確保する。
        const auto size = ImGui::GetContentRegionAvail();
        const auto padding = ImGui::GetStyle().WindowPadding;
        const bool moveX = resetScroll || pan.x != lastPan.x;
        const bool moveY = resetScroll || pan.y != lastPan.y;
        if (moveX) manualExtent.x = pan.x < 0 ? size.x-2*padding.x-pan.x : 0;
        if (moveY) manualExtent.y = pan.y < 0 ? size.y-2*padding.y-pan.y : 0;
        ImGui::SetNextWindowContentSize({std::max(extent.x,manualExtent.x)+offset.x,
                                         std::max(extent.y,manualExtent.y)+offset.y});
        // 通常フレームはホイールとスクロールバーの入力を ImGui に任せる。
        ImGui::SetNextWindowScroll({
            moveX || offset.x != canvasOffset.x ? offset.x-pan.x : -1.f,
            moveY || offset.y != canvasOffset.y ? offset.y-pan.y : -1.f});
        canvasOffset = offset;
        if (ImGui::BeginChild("Canvas",{},true,ImGuiWindowFlags_HorizontalScrollbar))
        {
            resetScroll = false;
            lastPan = pan = {offset.x-ImGui::GetScrollX(),offset.y-ImGui::GetScrollY()};
            Canvas();
        }
        ImGui::EndChild();
    }

    // シーンと遷移を図として描き、キャンバス上の操作を選択や配置に反映する。
    void Canvas()
    {
        const auto origin = ImGui::GetCursorScreenPos();
        const auto content = ImGui::GetContentRegionAvail();
        const auto size = ImGui::GetWindowSize();
        ImGui::InvisibleButton("graph",{std::max(content.x,size.x),std::max(content.y,size.y)});
        auto* draw = ImGui::GetWindowDrawList();
        const auto mouse = ImGui::GetMousePos();
        const auto delta = ImGui::GetIO().MouseDelta;
        constexpr float width = nodeWidth, row = rowHeight;
        constexpr auto mint = IM_COL32(95,226,190,255);
        auto pos = [&](const auto& n) { return ImVec2(origin.x+canvasOffset.x+n.x, origin.y+canvasOffset.y+n.y); };
        auto port = [&](ImVec2 a, int i) { return ImVec2(a.x+width, a.y+45+i*row); };
        auto link = [&](ImVec2 a, ImVec2 b, ImU32 color) {
            draw->AddBezierCubic(a,{a.x+75,a.y},{b.x-75,b.y},b,color,2);
            draw->AddTriangleFilled(b,{b.x-10,b.y-5},{b.x-10,b.y+5},color);
        };
        std::string hover;
        int socket = -1;
        for (const auto& [id,n] : flow.scenes)
        {
            auto a = pos(n);
            if (ImGui::IsItemHovered() && mouse.x >= a.x && mouse.x <= a.x+width+8 &&
                mouse.y >= a.y && mouse.y <= a.y+headerHeight+row*n.routes.size())
            {
                hover = id;
                socket = -1;
                for (int i = 0; i < static_cast<int>(n.routes.size()); ++i)
                {
                    if (mouse.x >= a.x+width-12 && std::abs(mouse.y-port(a,i).y)<12)
                    {
                        socket = i;
                    }
                }
            }
            int i = 0;
            for (const auto& r : n.routes)
            {
                if (!r.target.empty())
                {
                    auto b = pos(flow.scenes.at(r.target));
                    link(port(a,i),{b.x,b.y+15},id == selected ? mint : IM_COL32(110,151,185,255));
                }
                ++i;
            }
        }
        if (ImGui::IsItemActivated())
        {
            panning = hover.empty();
            if (!panning)
            {
                selected = hover;
            }
            if (!panning && socket < 0 && ImGui::IsMouseDoubleClicked(0))
            {
                openScene = hover;
                moving = false;
                connecting = -1;
                return;
            }
            connecting = socket;
            moving = !panning && socket < 0;
        }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
        {
            if (panning)
            {
                pan.x += delta.x;
                pan.y += delta.y;
            }
            if (moving && (delta.x || delta.y))
            {
                auto& n = flow.scenes.at(selected);
                n.x += delta.x;
                n.y += delta.y;
                status.clear();
            }
        }
        if (ImGui::IsMouseReleased(0))
        {
            if (connecting >= 0 && !hover.empty())
            {
                flow.scenes.at(selected).routes.at(connecting).target = hover;
                status.clear();
            }
            connecting = -1;
            moving = panning = false;
        }
        for (const auto& [id,n] : flow.scenes)
        {
            auto a = pos(n);
            ImVec2 b{a.x+width,a.y+headerHeight+row*n.routes.size()};
            draw->AddRectFilled(a,b,IM_COL32(34,45,59,255),6);
            draw->AddRect(a,b,id == selected || hover == id ? mint : IM_COL32(87,112,138,255),6);
            draw->PushClipRect(a,b,true);
            draw->AddText({a.x+10,a.y+7},id == flow.initial ? mint : IM_COL32_WHITE,
                          ((id == flow.initial ? Tr("START  ") : "")+id).c_str());
            int i = 0;
            for (const auto& r : n.routes)
            {
                auto p = port(a,i++);
                draw->AddText({a.x+10,p.y-8},IM_COL32(200,213,228,255),r.when.event.empty() ? Tr("(event)") : r.when.event.c_str());
            }
            draw->PopClipRect();
            i = 0;
            for (const auto& r : n.routes)
            {
                draw->AddCircleFilled(port(a,i++),6,r.target.empty() ? IM_COL32(255,170,85,255) : mint);
            }
        }
        if (connecting >= 0)
        {
            link(port(pos(flow.scenes.at(selected)),connecting),mouse,mint);
        }
    }

    void Draw()
    {
        ImGui::BeginDisabled(!Dirty());
        if (ImGui::Button(Label("Save")) || (Dirty() && SaveShortcut()))
        {
            try
            {
                flow.Validate(&project.CurrentEvents());
                toy::kit::SaveFlow(File(), flow, original ? &*original : nullptr);
                original = flow;
                status = Tr("Saved ") + Utf8(File());
            }
            catch (const std::exception& e)
            {
                status = e.what();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Reload")) && !project.game.empty())
        {
            reload = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Validate saved project")) && !project.game.empty())
        {
            try
            {
                const auto saved = toy::kit::ReadFlowProject(project.game);
                const auto& events = project.CurrentEvents();
                saved.Validate(events);
                status = Tr("Saved project validated.");
                const auto scenes = toy::kit::ListFlowScenes(project.game);
                for (const auto& [id, node] : saved.flow.scenes)
                    if (std::ranges::find(scenes, id) == scenes.end())
                        status += Tr("\nScene folder missing. Check registration in GameApp: ") + id;
                for (const auto& link : saved.ScenarioTransitions())
                    if (auto warning = link.Warning(events); !warning.empty())
                        status += Tr("\nWarning: ") + warning;
            }
            catch (const std::exception& e) { status = e.what(); }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Reset view")))
        {
            pan = {};
            resetScroll = true;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(Dirty() ? "GameFlow.json *" : "GameFlow.json");
        ImGui::TextWrapped("%s",status.empty() ? Tr("Drag a dot to connect / Drag background to pan / Select a scene to focus") : status.c_str());
        if (loaded)
        {
            ImGui::BeginChild("Inspector",{295,0},true);
            Inspector();
            ImGui::EndChild();
            ImGui::SameLine();
            DrawCanvas();
        }
    }
};
}
