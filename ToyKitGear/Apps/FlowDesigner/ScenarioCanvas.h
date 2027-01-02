#pragma once
#include "GearUI/Theme.h"
#include "Navigation.h"

namespace flow_designer {
inline std::string Destination(const toy::kit::ScenarioRoute& route)
{
    if (!route.next.empty())
    {
        return " > " + route.next;
    }
    if (route.emission)
    {
        return " ! " + route.emission->event;
    }
    return Tr(" / End");
}

struct ScenarioCanvas
{
    Navigation& nav;
    using View = Navigation::View;

    int drag{-1};
    int socket{-1};

    void Draw()
    {
        const auto origin = ImGui::GetCursorScreenPos();
        auto size = ImGui::GetContentRegionAvail();
        if (size.x < 1 || size.y < 1)
        {
            return;
        }
        ImGui::InvisibleButton("graph", size);
        const auto& io = ImGui::GetIO();
        const auto mouse = io.MousePos;
        auto point = [&](float x, float y) {
            return ImVec2(origin.x + nav.pan.x + x * nav.zoom, origin.y + nav.pan.y + y * nav.zoom);
        };
        constexpr float width = 280;
        if (nav.centerScenario)
        {
            const auto& pos = nav.positions.at(nav.selected);
            nav.pan = {size.x * .5f - (pos.x + width * .5f) * nav.zoom,
                       size.y * .5f - (pos.y + nav.Height(nav.selected) * .5f) * nav.zoom};
            nav.centerScenario = false;
        }
        if (ImGui::IsItemHovered() && io.MouseWheel != 0)
        {
            const float old = nav.zoom;
            nav.zoom = std::clamp(old * std::pow(1.12f, io.MouseWheel), .45f, 1.65f);
            nav.pan.x += (mouse.x - origin.x - nav.pan.x) * (1 - nav.zoom / old);
            nav.pan.y += (mouse.y - origin.y - nav.pan.y) * (1 - nav.zoom / old);
        }
        auto hitNode = [&] {
            for (int i = static_cast<int>(nav.positions.size()) - 1; i >= 0; --i)
            {
                const auto p = point(nav.positions[i].x, nav.positions[i].y);
                if (mouse.x >= p.x && mouse.x < p.x + width * nav.zoom &&
                    mouse.y >= p.y && mouse.y < p.y + nav.Height(i) * nav.zoom)
                {
                    return i;
                }
            }
            return -1;
        };
        auto port = [&](int index, int row) {
            return point(nav.positions[index].x + width, nav.positions[index].y + 105 + row * 26);
        };
        if (ImGui::IsItemActivated())
        {
            drag = hitNode();
            socket = -1;
            for (int i = static_cast<int>(nav.positions.size()) - 1; i >= 0 && socket < 0; --i)
            {
                const auto& node = nav.Nodes()[i];
                int rows = !node.choices.empty() ? static_cast<int>(node.choices.size()) : 1;
                for (int n = 0; n < rows; ++n)
                {
                    auto p = port(i,n);
                    if (std::abs(mouse.x - p.x) <= 9 && std::abs(mouse.y - p.y) <= 9)
                    {
                        drag = i;
                        socket = n;
                        break;
                    }
                }
            }
            if (drag >= 0)
            {
                nav.Select(drag);
            }
        }
        if (socket >= 0 && ImGui::IsItemDeactivated())
        {
            const int target = hitNode();
            if (target >= 0 && io.MouseDragMaxDistanceSqr[0] > 36.f)
            {
                auto& node = nav.Nodes()[drag];
                auto& route = node.routes[socket];
                route = {};
                route.next = nav.Nodes()[target].id;
            }
            socket = -1;
        }
        if (socket < 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
        {
            if (drag < 0)
            {
                nav.pan.x += io.MouseDelta.x;
                nav.pan.y += io.MouseDelta.y;
            }
            else
            {
                auto& p = nav.positions[drag];
                p.x += io.MouseDelta.x / nav.zoom;
                p.y += io.MouseDelta.y / nav.zoom;
                nav.Nodes()[drag].editorPos = {p.x,p.y};
            }
        }

        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, {origin.x+size.x, origin.y+size.y}, true);
        const auto palette = toy::kit::gear::theme::Graph();
        draw->AddRectFilled(origin, {origin.x+size.x, origin.y+size.y}, palette.canvas);
        const float step = 28 * nav.zoom;
        for (float x = std::fmod(nav.pan.x, step); x < size.x; x += step)
        {
            for (float y = std::fmod(nav.pan.y, step); y < size.y; y += step)
            {
                draw->AddCircleFilled({origin.x+x,origin.y+y}, 1, palette.grid, 4);
            }
        }
        const auto mint = palette.accent;
        const auto blue = palette.blue;
        const auto gold = palette.gold;
        const auto white = palette.text;
        for (int i = 0; i < static_cast<int>(nav.positions.size()); ++i)
        {
            auto& node = nav.Nodes()[i];
            const auto p = nav.positions[i];
            auto link = [&](toy::kit::ScenarioRoute& route, int row) {
                if (route.next.empty())
                {
                    return;
                }
                int target = nav.doc.data.Find(route.next);
                if (target < 0)
                {
                    return;
                }
                auto q = nav.positions[target];
                auto a = point(p.x+width, p.y+105+row*26);
                auto b = point(q.x+width, q.y+16);
                auto color = i == nav.selected || target == nav.selected ? mint : blue;
                float bend = (42 + 18*row) * nav.zoom;
                draw->AddBezierCubic(a, {a.x+bend,a.y}, {b.x+bend,b.y}, b, color, 2);
                draw->AddTriangleFilled(b, {b.x+9,b.y-5}, {b.x+9,b.y+5}, color);
            };
            int row = 0;
            for (auto& route : node.routes)
            {
                link(route, row++);
            }
        }
        for (int i = 0; i < static_cast<int>(nav.positions.size()); ++i)
        {
            auto& node = nav.Nodes()[i];
            const auto p = nav.positions[i];
            auto at = [&](float x, float y){ return point(p.x+x,p.y+y); };
            const auto a = at(0,0), b = at(width,nav.Height(i));
            if (b.x < origin.x || a.x > origin.x+size.x || b.y < origin.y || a.y > origin.y+size.y)
            {
                continue;
            }
            const bool start = node.id == nav.doc.data.start;
            draw->AddRectFilled(a,b,palette.node,7);
            draw->AddRect(a,b,i == nav.selected ? mint : palette.border,7.f,2.f);
            auto text = [&](float y, ImU32 color, const std::string& value) {
                draw->PushClipRect(at(10,y),at(width-10,y+21),true);
                draw->AddText(ImGui::GetFont(),16*nav.zoom,at(12,y),color,value.c_str());
                if (socket >= 0 && ImGui::IsItemActive())
                {
                    const auto a = port(drag,socket);
                    draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
                }
                draw->PopClipRect();
            };
            text(8,start ? mint : blue,(start ? Tr("START   ") : "") + node.id +
                    (node.environment.has_value() ? "   /   " + *node.environment : ""));
            text(34,white,(node.speaker.empty() ? Tr("Narration") : node.speaker) +
                    (node.camera.has_value() ? "   /   " + node.camera->position : ""));
            text(59,palette.detail,node.text);
            draw->AddLine(at(10,85),at(width-10,85),palette.grid);
            auto row = [&](toy::kit::ScenarioRoute& route, int n, const std::string& title) {
                auto color = route.emission ? gold : blue;
                text(96+26*n,color,title + Destination(route));
                draw->AddCircleFilled(at(width,105+26*n),4*nav.zoom,color);
            };
            for (int n = 0; n < static_cast<int>(node.routes.size()); ++n)
            {
                row(node.routes[n], n, node.choices.empty() ? "" : node.choices[n]);
            }
        }
        if (socket >= 0 && ImGui::IsItemActive())
        {
            const auto a = port(drag,socket);
            draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
        }
        draw->PopClipRect();
    }
};
} // namespace flow_designer
