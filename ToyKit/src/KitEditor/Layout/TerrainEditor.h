#pragma once

#include "TerrainMesh.h"
#include "KitStudio/StudioPaths.h"
#include <imgui.h>
#include <memory>
#include <cstdio>

namespace toy::kit {

class TerrainEditor
{
    std::unique_ptr<TerrainMesh> mesh;
    std::string error;
    char name[128]{};
    int tool{};
    bool lower{};
    float radius{}, strength{.4f}, level{};

    void Canvas(float side)
    {
        const auto origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##terrain", {side,side});
        const bool hover = ImGui::IsItemHovered();
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        const auto& io = ImGui::GetIO();
        const bool sculpt = tool == TerrainMesh::RaiseLower;
        const bool lowering = sculpt && (lower != io.KeyShift);
        const auto lo = mesh->low, hi = mesh->high;
        const float span = std::max(hi.x-lo.x, hi.z-lo.z);
        const float scale = side/span;
        const ImVec2 center(origin.x+side*.5f, origin.y+side*.5f);
        const float cx = (lo.x+hi.x)*.5f, cz = (lo.z+hi.z)*.5f;
        auto project = [&](Vector3 p) {
            return ImVec2(center.x+(p.x-cx)*scale, center.y+(p.z-cz)*scale);
        };
        const auto mouse = io.MousePos;
        float x = cx+(mouse.x-center.x)/scale, z = cz+(mouse.y-center.y)/scale;
        if (hover && io.MouseWheel)
            radius = std::clamp(radius * std::pow(1.1f,io.MouseWheel),span*.005f,span*.5f);
        if (ImGui::IsItemActivated()) mesh->BeginStroke();
        if (ImGui::IsItemActive() && hover)
        {
            float amount = std::min(1.f, strength*std::min(io.DeltaTime,.05f)*8);
            if (lowering) amount = -amount;
            mesh->Brush(static_cast<TerrainMesh::Tool>(tool),x,z,radius,amount,level);
        }

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(origin.x+side, origin.y+side);
        draw->PushClipRect(origin,end,true);
        draw->AddRectFilled(origin,end,IM_COL32(24,30,37,255));
        const auto& points = mesh->vertices;
        const auto& indices = mesh->triangles;
        auto [minY,maxY] = std::minmax_element(points.begin(),points.end(),
            [](auto a, auto b) { return a.y < b.y; });
        const auto flags = draw->Flags;
        draw->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        for (size_t i = 0; i < indices.size(); i += 3)
        {
            auto a = points[indices[i]], b = points[indices[i+1]], c = points[indices[i+2]];
            auto normal = Vector3::Cross(b-a,c-a);
            if (normal.y == 0) continue;
            normal.Normalize();
            float h = ((a.y+b.y+c.y)/3-minY->y)/std::max(.01f,maxY->y-minY->y);
            float light = .8f + .3f*(normal.x+normal.z);
            auto color = ImGui::GetColorU32(ImVec4((.15f+.8f*h)*light,(.4f+.5f*h)*light,.49f*light,1));
            draw->AddTriangleFilled(project(a),project(b),project(c),color);
        }
        draw->Flags = flags;
        if (hover)
        {
            draw->AddCircle(mouse,radius*scale,IM_COL32_BLACK,64,3);
            const auto color = lowering ? IM_COL32(255,158,70,255) : IM_COL32(85,224,255,255);
            draw->AddCircle(mouse,radius*scale,sculpt ? color : IM_COL32_WHITE,64,1.5f);
            if (sculpt)
            {
                const float r = ImGui::GetFontSize()*.65f;
                const ImVec2 badge(mouse.x + 1.6f*r, mouse.y - 1.6f*r);
                draw->AddCircleFilled(badge,r,IM_COL32_BLACK);
                draw->AddLine({badge.x-r*.6f,badge.y},{badge.x+r*.6f,badge.y},color,2);
                if (!lowering)
                    draw->AddLine({badge.x,badge.y-r*.6f},{badge.x,badge.y+r*.6f},color,2);
            }
        }
        draw->PopClipRect();
        ImGui::Text("Local Y   %.2f ... %.2f",minY->y,maxY->y);
    }

public:
    bool Draw(const StudioPaths& paths, std::string& model)
    {
        namespace fs = std::filesystem;
        const fs::path source(model);
        if (source.extension() != ".glb") return false;
        if (ImGui::Button("Terrain Edit..."))
        {
            mesh.reset();
            error.clear();
            try
            {
                mesh = std::make_unique<TerrainMesh>(paths.Resolve(model));
                if (sizeof(ImDrawIdx) == 2 && !(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasVtxOffset)
                    && mesh->triangles.size() > 54000)
                    throw std::runtime_error("Terrain preview exceeds 18,000 triangles on this renderer.");
                radius = std::max(mesh->high.x-mesh->low.x,mesh->high.z-mesh->low.z)*.07f;
                std::snprintf(name,sizeof name,"%s_Edit",source.stem().string().c_str());
                tool = TerrainMesh::RaiseLower;
                lower = false;
                level = 0;
            }
            catch (const std::exception& ex) { mesh.reset(); error = ex.what(); }
            ImGui::OpenPopup("Terrain Edit");
        }
        if (!ImGui::BeginPopupModal("Terrain Edit",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
            return false;
        bool saved = false;
        if (mesh)
        {
            const auto size = ImGui::GetIO().DisplaySize;
            const bool compact = size.x < 670;
            const float side = compact
                ? std::clamp(std::min(size.x-55,size.y-360),160.f,420.f)
                : std::clamp(std::min(size.x-370,size.y-150),180.f,620.f);
            ImGui::BeginGroup();
            Canvas(side);
            ImGui::EndGroup();
            if (!compact) ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::PushItemWidth(165);
            ImGui::TextUnformatted(source.filename().string().c_str());
            ImGui::Combo("Brush",&tool,"Raise / Lower\0Smooth\0Flatten\0Restore\0");
            if (tool == TerrainMesh::RaiseLower)
            {
                if (ImGui::RadioButton("+ Raise", !lower)) lower = false;
                ImGui::SameLine();
                if (ImGui::RadioButton("- Lower", lower)) lower = true;
                ImGui::SameLine();
                ImGui::TextDisabled("Shift: reverse");
            }
            const float span = std::max(mesh->high.x-mesh->low.x,mesh->high.z-mesh->low.z);
            ImGui::SliderFloat("Radius",&radius,span*.005f,span*.5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Strength",&strength,.01f,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            if (tool == TerrainMesh::Flatten)
                ImGui::DragFloat("Local Y",&level,.05f,-1e5f,1e5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("Drag to paint\nWheel to resize / Cmd or Ctrl+Z to undo");
            ImGui::BeginDisabled(!mesh->CanUndo());
            if (ImGui::Button("Undo") || (!ImGui::GetIO().WantTextInput &&
                ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z))) mesh->Undo();
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Reset All")) mesh->Reset();

            ImGui::SeparatorText("Terrain GLB");
            ImGui::InputText(".glb",name,sizeof name);
            const bool valid = StudioPaths::ValidId(name);
            if (!valid) ImGui::TextDisabled("Use A-Z, a-z, digits and _");
            ImGui::BeginDisabled(!valid);
            bool copy = ImGui::Button("Save As");
            ImGui::EndDisabled();
            bool replace = false;
            if (mesh->EditedCopy() && source.parent_path() == paths.Relative(StudioPaths::Terrain))
            {
                ImGui::SameLine();
                if (ImGui::Button("Overwrite GLB...")) ImGui::OpenPopup("Overwrite?");
                if (ImGui::BeginPopupModal("Overwrite?",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
                {
                    ImGui::TextUnformatted("この GLB を共有する全シーンに反映されます。");
                    replace = ImGui::Button("Overwrite");
                    ImGui::SameLine();
                    if (ImGui::Button("Back") || replace) ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
            }
            ImGui::TextDisabled("Save JSON + restart to apply.");
            if (copy || replace)
            {
                try
                {
                    auto target = replace ? source : paths.Relative(StudioPaths::Terrain) / (std::string(name)+".glb");
                    mesh->Save(paths.Resolve(target),replace);
                    model = target.generic_string();
                    saved = true;
                }
                catch (const std::exception& ex) { error = ex.what(); }
            }
            ImGui::PopItemWidth();
            ImGui::EndGroup();
        }
        if (!error.empty())
        {
            ImGui::PushTextWrapPos(440);
            ImGui::TextColored({1,.6f,.4f,1},"%s",error.c_str());
            ImGui::PopTextWrapPos();
        }
        if (saved || ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            mesh.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return saved;
    }
};
} // namespace toy::kit
