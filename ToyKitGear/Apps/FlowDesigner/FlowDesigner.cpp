#include "Entry.h"
#include "Launcher/AssetLaunch.h"
#include "SceneFolders.h"
#include "GearUI/ImGuiSystem.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <optional>
#include <cmath>
#include "GearUI/EditorUI.h"

namespace flow_designer {
using toy::kit::FlowDefinition;
using toy::kit::GearPaths;
using studio::Utf8;
namespace fs = std::filesystem;

struct FlowDesigner::Workspace
{
    std::vector<fs::path> games = studio::FindGames();
    fs::path game, pending;
    FlowDefinition flow;
    SceneFolders folders;
    std::optional<FlowDefinition> original;
    std::string selected, newID, status;
    bool dirty = false, loaded = false, moving = false, panning = false;
    int connecting = -1;
    ImVec2 pan{};
    toy::kit::gear::ImGuiSystem::PanelHandle panel;

    explicit Workspace(FlowDesigner& app)
    {
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
        if (games.empty())
        {
            status = "No KitGear projects found.";
            return;
        }
        auto& launch = toy::launcher::AssetLaunch::Current();
        if (!launch.game.empty())
        {
            Open(launch.game);
            launch = {};
            return;
        }
        for (const auto& path : games)
        {
            if (fs::exists(path / "KitGear/GameFlow.json"))
            {
                Open(path);
                return;
            }
        }
        Open(games.front());
    }

    fs::path File() const { return game / "KitGear/GameFlow.json"; }

    void RefreshFolders()
    {
        try
        {
            folders.Refresh(game);
            status.clear();
        }
        catch (const std::exception& e)
        {
            status = e.what();
        }
    }

    void Open(const fs::path& path)
    {
        game = path;
        original.reset();
        flow = {};
        pan = {};
        selected.clear();
        newID.clear();
        folders = {};
        RefreshFolders();
        loaded = dirty = moving = panning = false;
        connecting = -1;
        try
        {
            if (fs::exists(File()))
            {
                flow = FlowDefinition::Load(File());
                original = flow;
            }
            else
            {
                for (const auto& id : folders.ids)
                {
                    flow.scenes[id] = {};
                }
                int i = 0;
                for (auto& [id, node] : flow.scenes)
                {
                    node.x = 35 + (i % 3) * 245;
                    node.y = 35 + (i / 3) * 160;
                    ++i;
                }
                if (!flow.scenes.empty())
                {
                    flow.initial = flow.scenes.begin()->first;
                }
                if (status.empty())
                {
                    status = "New flow. Check scene IDs and choose the start scene before saving.";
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

    void RequestOpen(const fs::path& path)
    {
        if (dirty)
        {
            pending = path;
        }
        else
        {
            Open(path);
        }
    }

    void Changed() { dirty = true; status.clear(); }

    void AddScene(std::string id)
    {
        float bottom = 35;
        for (const auto& [name, node] : flow.scenes)
        {
            bottom = std::max(bottom, node.y + 75.f + 29.f * static_cast<float>(node.routes.size()));
        }
        flow.scenes[id] = {35, bottom, {}};
        pan = {10, 60.f - bottom};
        if (flow.initial.empty())
        {
            flow.initial = id;
        }
        selected = id;
        newID.clear();
        Changed();
    }

    // 選択したシーンや遷移の設定を編集し、図と共有している定義に反映する。
    void Inspector()
    {
        ImGui::TextDisabled("SCENES");
        for (const auto& [id, node] : flow.scenes)
        {
            if (ImGui::Selectable((id + (id == flow.initial ? "    START" : "")).c_str(), selected == id))
            {
                selected = id;
                pan = {45 - node.x, 60 - node.y};
            }
        }
        ImGui::Separator();
        ImGui::TextDisabled("AVAILABLE SCENES");
        ImGui::SameLine();
        if (ImGui::SmallButton("Refresh"))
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
        ImGui::InputTextWithHint("##id", "Registered scene ID", &newID);
        ImGui::BeginDisabled(!GearPaths::ValidId(newID) || flow.scenes.count(newID));
        if (ImGui::Button("Add scene"))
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
        if (ImGui::RadioButton("Start scene", selected == flow.initial))
        {
            flow.initial = selected;
            Changed();
        }
        auto& routes = flow.scenes.at(selected).routes;
        for (int i = 0; i < static_cast<int>(routes.size()); ++i)
        {
            ImGui::PushID(i);
            ImGui::Separator();
            auto& r = routes[i];
            if (ImGui::InputText("Signal", &r.signal))
            {
                Changed();
            }
            if (ImGui::BeginCombo("To", r.target.empty() ? "Choose scene" : r.target.c_str()))
            {
                for (const auto& [id, node] : flow.scenes)
                {
                    if (ImGui::Selectable(id.c_str(), r.target == id))
                    {
                        r.target = id;
                        Changed();
                    }
                }
                ImGui::EndCombo();
            }
            if (toy::kit::gear::editor::DangerButton("Remove route", {}, true))
            {
                routes.erase(routes.begin() + i);
                Changed();
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (ImGui::Button("+ Signal"))
        {
            routes.emplace_back();
            Changed();
        }
        ImGui::Separator();
        if (toy::kit::gear::editor::DangerButton("Remove scene..."))
        {
            ImGui::OpenPopup("Remove scene");
        }
        if (ImGui::BeginPopup("Remove scene"))
        {
            if (toy::kit::gear::editor::DangerButton("Delete node and its routes"))
            {
                flow.scenes.erase(selected);
                for (auto& [id, node] : flow.scenes)
                {
                    std::erase_if(node.routes, [&](const auto& r) { return r.target == selected; });
                }
                if (flow.initial == selected)
                {
                    flow.initial.clear();
                }
                selected.clear();
                Changed();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // シーンと遷移を図として描き、キャンバス上の操作を選択や配置に反映する。
    void Canvas()
    {
        const auto origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("graph", ImGui::GetContentRegionAvail());
        auto* draw = ImGui::GetWindowDrawList();
        const auto mouse = ImGui::GetMousePos();
        const auto delta = ImGui::GetIO().MouseDelta;
        constexpr float width = 185, row = 29;
        constexpr auto mint = IM_COL32(95,226,190,255);
        auto pos = [&](const auto& n) { return ImVec2(origin.x+pan.x+n.x, origin.y+pan.y+n.y); };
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
                mouse.y >= a.y && mouse.y <= a.y+36+row*n.routes.size())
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
                Changed();
            }
        }
        if (ImGui::IsMouseReleased(0))
        {
            if (connecting >= 0 && !hover.empty())
            {
                flow.scenes.at(selected).routes.at(connecting).target = hover;
                Changed();
            }
            connecting = -1;
            moving = panning = false;
        }
        for (const auto& [id,n] : flow.scenes)
        {
            auto a = pos(n);
            ImVec2 b{a.x+width,a.y+36+row*n.routes.size()};
            draw->AddRectFilled(a,b,IM_COL32(34,45,59,255),6);
            draw->AddRect(a,b,id == selected || hover == id ? mint : IM_COL32(87,112,138,255),6);
            draw->PushClipRect(a,b,true);
            draw->AddText({a.x+10,a.y+7},id == flow.initial ? mint : IM_COL32_WHITE,
                          ((id == flow.initial ? "START  " : "")+id).c_str());
            int i = 0;
            for (const auto& r : n.routes)
            {
                auto p = port(a,i++);
                draw->AddText({a.x+10,p.y-8},IM_COL32(200,213,228,255),r.signal.empty() ? "(signal)" : r.signal.c_str());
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
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Game Flow Designer",nullptr,ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({.4f,.9f,.75f,1},"GAME FLOW DESIGNER");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200);
        if (ImGui::BeginCombo("##game",Utf8(game.filename()).c_str()))
        {
            for (const auto& path : games)
            {
                if (ImGui::Selectable(Utf8(path.filename()).c_str(),path == game))
                {
                    RequestOpen(path);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!loaded || (original && !dirty));
        if (ImGui::Button("Save"))
        {
            try
            {
                flow.Save(File(), original ? &*original : nullptr);
                original = flow;
                dirty = false;
                status = "Saved " + Utf8(File());
            }
            catch (const std::exception& e)
            {
                status = e.what();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Reload") && !game.empty())
        {
            RequestOpen(game);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset view"))
        {
            pan = {};
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(dirty ? "GameFlow.json *" : "GameFlow.json");
        ImGui::TextWrapped("%s",status.empty() ? "Drag a dot to connect / Drag background to pan / Select a scene to focus" : status.c_str());
        if (loaded)
        {
            ImGui::BeginChild("Inspector",{295,0},true);
            Inspector();
            ImGui::EndChild();
            ImGui::SameLine();
            if (ImGui::BeginChild("Canvas",{},true,ImGuiWindowFlags_NoScrollbar))
            {
                Canvas();
            }
            ImGui::EndChild();
        }
        if (!pending.empty())
        {
            ImGui::OpenPopup("Discard unsaved changes?");
        }
        if (ImGui::BeginPopupModal("Discard unsaved changes?",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::Button("Discard"))
            {
                Open(pending);
                pending.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                pending.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }
};

FlowDesigner::FlowDesigner() = default;
FlowDesigner::~FlowDesigner() = default;
void FlowDesigner::InitGame() { mWorkspace = std::make_unique<Workspace>(*this); }
void FlowDesigner::UpdateGame(float) {}
void FlowDesigner::ShutdownGame() { mWorkspace.reset(); }
}
