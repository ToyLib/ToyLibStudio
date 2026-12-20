#pragma once

#include "Project.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>

namespace character_designer {

struct MarkerPanel
{
    using Markers = std::vector<toy::kit::CharacterMarker>;
    size_t selected = 0;
    bool visible = false;

    static bool Valid(const Markers& markers)
    {
        for (const auto& m : markers)
        {
            if (m.id.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
                std::ranges::count(markers, m.id, &toy::kit::CharacterMarker::id) != 1 ||
                !std::ranges::all_of(m.position, [](float v) { return std::isfinite(v); }))
            {
                return false;
            }
        }
        return true;
    }

    void Add(Markers& markers, std::array<float, 3> position)
    {
        size_t n = 1;
        std::string id;
        do
        {
            id = "Marker" + std::to_string(n++);
        } while (std::ranges::find(markers, id, &toy::kit::CharacterMarker::id) != markers.end());
        selected = markers.size();
        markers.push_back({id, position});
        visible = true;
    }

    void Remove(Markers& markers)
    {
        markers.erase(markers.begin() + selected);
        if (selected && selected == markers.size())
        {
            --selected;
        }
    }

    void Draw(Markers& markers, float& height, bool& top)
    {
        if (ImGui::Button("+ Marker"))
        {
            Add(markers, {0, height, 0});
        }
        if (markers.empty())
        {
            ImGui::TextWrapped("顔や胸など、カメラで注視する位置を追加します。");
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("Duplicate"))
        {
            Add(markers, markers[selected].position);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            Remove(markers);
            return;
        }
        if (ImGui::BeginListBox("##markers", {-1, ImGui::GetTextLineHeightWithSpacing() * 5}))
        {
            for (size_t i = 0; i < markers.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                const auto& id = markers[i].id;
                if (ImGui::Selectable(id.empty() ? "(empty)" : id.c_str(), i == selected))
                {
                    selected = i;
                }
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }
        auto& marker = markers[selected];
        ImGui::PushID(static_cast<int>(selected));
        ImGui::InputText("Marker ID", &marker.id);
        ImGui::DragFloat3("X / Y / Z", marker.position.data(), .01f, 0, 0, "%.3f");
        if (ImGui::Button("この高さを見る") && std::isfinite(marker.position[1]))
        {
            height = marker.position[1];
            top = false;
            visible = true;
        }
        ImGui::TextWrapped("足元を原点とする固定位置です。Y は高さ、+Z は前方です。モーションには追従しません。");
        ImGui::TextWrapped("ID を変更・削除した場合はシナリオの lookAt.marker も確認してください。");
        ImGui::PopID();
    }
};

} // namespace character_designer
