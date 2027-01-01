#pragma once
#include "KitCore/Project/DefinitionPaths.h"

#include "GearUI/Theme.h"
#include "KitWorld/Terrain/TerrainMesh.h"
#include "KitWorld/Terrain/TerrainDocument.h"
#include <imgui.h>
#include <memory>
#include <optional>
#include <cstdio>
#include "GearUI/Text.h"

using toy::kit::gear::Items;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

// 地形編集の入力をブラシ操作に変換し、編集中のメッシュとプレビューを管理する。
class TerrainEditor
{
public:
    struct BrushPreview
    {
        float x, z, radius;
        ImU32 color;
    };

private:
    std::unique_ptr<TerrainMesh> mesh;
    TerrainDocument document;
    bool changed{};
    float falloff{2};
    std::string error;
    char name[128]{};
    int tool{};
    bool lower{};
    float radius{}, strength{.4f}, level{};

    bool Lowering() const
    {
        return tool == TerrainMesh::RaiseLower && (lower != ImGui::GetIO().KeyShift);
    }

    void Paint(float x, float canvasZ, bool begin)
    {
        if (begin)
        {
            mesh->BeginStroke();
        }
        const float amount = std::min(1.f,strength*std::min(ImGui::GetIO().DeltaTime,.05f)*8);
        mesh->Brush(static_cast<TerrainMesh::Tool>(tool),x,canvasZ,radius,Lowering() ? -amount : amount,level,falloff);
        changed = true;
    }

    bool SyncHeights(TerrainData& grid)
    {
        if (!changed)
        {
            return false;
        }
        grid.heights = mesh->Heights();
        changed = false;
        return true;
    }

    // メッシュを編集領域へ投影し、ポインター位置からブラシが作用する地形上の点を求める。
    void Canvas(float side, float yaw = 0, std::optional<BrushPreview>* preview = nullptr)
    {
        const auto origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##terrain", {side,side});
        const bool hover = ImGui::IsItemHovered();
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        const auto& io = ImGui::GetIO();
        const bool sculpt = tool == TerrainMesh::RaiseLower;
        const bool lowering = Lowering();
        const auto lo = mesh->low, hi = mesh->high;
        const float span = std::max(hi.x-lo.x, hi.z-lo.z);
        // Rotate the top view with the preview camera and fit all four corners.
        const float cYaw = std::cos(yaw), sYaw = std::sin(yaw);
        const float w = hi.x-lo.x, d = hi.z-lo.z;
        const float scale = side/std::max(w*std::abs(cYaw)+d*std::abs(sYaw),
                                          w*std::abs(sYaw)+d*std::abs(cYaw));
        const ImVec2 center(origin.x+side*.5f, origin.y+side*.5f);
        const float cx = (lo.x+hi.x)*.5f, cz = (lo.z+hi.z)*.5f;
        auto project = [&](Vector3 p) {
            const float dx = p.x-cx, dz = p.z-cz;
            return ImVec2(center.x+(cYaw*dx-sYaw*dz)*scale, center.y+(sYaw*dx+cYaw*dz)*scale);
        };
        const auto mouse = io.MousePos;
        const float mx = (mouse.x-center.x)/scale, my = (mouse.y-center.y)/scale;
        const float x = cx+cYaw*mx+sYaw*my, z = cz-sYaw*mx+cYaw*my;
        if (hover && io.MouseWheel)
        {
            radius = std::clamp(radius * std::pow(1.1f,io.MouseWheel),span*.005f,span*.5f);
        }
        if (ImGui::IsItemActive() && hover)
        {
            Paint(x,z,ImGui::IsItemActivated());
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
        if (mesh->resolution)
        {
            // Bound the top view's vertex count even with 16-bit ImDrawIdx.
            const unsigned n = std::min(129u,mesh->resolution);
            draw->PrimReserve(6*(n-1)*(n-1),n*n);
            const auto base = draw->_VtxCurrentIdx;
            const auto white = ImGui::GetFontTexUvWhitePixel();
            for (unsigned row = 0; row < n; ++row)
            {
                for (unsigned col = 0; col < n; ++col)
                {
                    const unsigned r = row*(mesh->resolution-1)/(n-1);
                    const unsigned c = col*(mesh->resolution-1)/(n-1);
                    const auto& p = points[r*mesh->resolution+c];
                    const float h = (p.y-minY->y)/std::max(.01f,maxY->y-minY->y);
                    draw->PrimWriteVtx(project(p),white,ImGui::GetColorU32(ImVec4(.14f+.8f*h,.38f+.5f*h,.47f,1)));
                    if (row+1 == n || col+1 == n)
                    {
                        continue;
                    }
                    const unsigned a = base+row*n+col;
                    for (auto index : {a,a+1,a+n,a+n,a+1,a+n+1})
                    {
                        draw->PrimWriteIdx(ImDrawIdx(index));
                    }
                }
            }
        }
        else
        {
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                auto a = points[indices[i]], b = points[indices[i+1]], c = points[indices[i+2]];
                auto normal = Vector3::Cross(b-a,c-a);
                if (normal.y == 0)
                {
                    continue;
                }
                normal.Normalize();
                float h = ((a.y+b.y+c.y)/3-minY->y)/std::max(.01f,maxY->y-minY->y);
                float light = .8f + .3f*(normal.x+normal.z);
                auto color = ImGui::GetColorU32(ImVec4((.15f+.8f*h)*light,(.4f+.5f*h)*light,.49f*light,1));
                draw->AddTriangleFilled(project(a),project(b),project(c),color);
            }
        }
        draw->Flags = flags;
        if (hover)
        {
            draw->AddCircle(mouse,radius*scale,IM_COL32_BLACK,64,3);
            const auto cursor = Cursor(x,-z);
            const auto color = cursor.color;
            draw->AddCircle(mouse,radius*scale,color,64,1.5f);
            if (preview)
            {
                *preview = cursor;
            }
            if (sculpt)
            {
                const float r = ImGui::GetFontSize()*.65f;
                const ImVec2 badge(mouse.x + 1.6f*r, mouse.y - 1.6f*r);
                draw->AddCircleFilled(badge,r,IM_COL32_BLACK);
                draw->AddLine({badge.x-r*.6f,badge.y},{badge.x+r*.6f,badge.y},color,2);
                if (!lowering)
                {
                    draw->AddLine({badge.x,badge.y-r*.6f},{badge.x,badge.y+r*.6f},color,2);
                }
            }
        }
        draw->PopClipRect();
        ImGui::Text(Tr("Local Y   %.2f ... %.2f"),minY->y,maxY->y);
    }

    void BrushControls(bool full)
    {
        ImGui::Combo(Label("Brush"),&tool,Items("Raise / Lower\0Smooth\0Flatten\0Restore\0"));
        if (tool == TerrainMesh::RaiseLower)
        {
            if (ImGui::RadioButton(Label("+ Raise"), !lower))
            {
                lower = false;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton(Label("- Lower"), lower))
            {
                lower = true;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", Tr("Shift: reverse"));
        }
        const float span = std::max(mesh->high.x-mesh->low.x,mesh->high.z-mesh->low.z);
        ImGui::SliderFloat(Label("Radius"),&radius,span*.005f,span*.5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat(Label("Strength"),&strength,.01f,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        if (full)
        {
            ImGui::SliderFloat(Label("Falloff"),&falloff,.25f,5.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        }
        if (tool == TerrainMesh::Flatten)
        {
            ImGui::DragFloat(Label("Local Y"),&level,.05f,-1e5f,1e5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::TextDisabled("%s", Tr("Drag to paint\nWheel to resize / Cmd or Ctrl+Z to undo"));
        ImGui::BeginDisabled(!mesh->CanUndo());
        if (ImGui::Button(Label("Undo")) || (!ImGui::GetIO().WantTextInput &&
            ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)))
        {
            mesh->Undo();
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!mesh->CanRedo());
        if (ImGui::Button(Label("Redo")))
        {
            mesh->Redo();
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Reset All")))
        {
            mesh->Reset();
            changed = true;
        }
    }

public:
    void Start(const TerrainData& grid)
    {
        mesh = std::make_unique<TerrainMesh>(grid);
        radius = std::max(grid.width,grid.depth)*.07f;
        tool = TerrainMesh::RaiseLower;
        lower = changed = false;
        level = 0;
        falloff = 2;
    }

    bool Sculpt(TerrainData& grid, float side, float yaw, std::optional<BrushPreview>& preview)
    {
        ImGui::PushItemWidth(165);
        Canvas(side,yaw,&preview);
        BrushControls(true);
        ImGui::PopItemWidth();
        return SyncHeights(grid);
    }

    BrushPreview Cursor(float x, float z) const
    {
        const auto color = Lowering() ? IM_COL32(255,158,70,255) : IM_COL32(85,224,255,255);
        return {x,z,radius,tool == TerrainMesh::RaiseLower ? color : IM_COL32_WHITE};
    }

    bool SculptAt(TerrainData& grid, const BrushPreview& cursor, bool begin)
    {
        // TerrainMesh stores Z in the downward canvas direction.
        Paint(cursor.x,-cursor.z,begin);
        return SyncHeights(grid);
    }

    bool UndoStroke(TerrainData& grid)
    {
        if (!mesh->CanUndo())
        {
            return false;
        }
        mesh->Undo();
        grid.heights = mesh->Heights();
        return true;
    }

    // 生成地形と持ち込んだ GLB を区別して開き、ブラシ操作と保存を編集対象に反映する。
    bool Draw(const DefinitionPaths& paths, std::string& model)
    {
        namespace fs = std::filesystem;
        const fs::path source(model);
        const bool generated = !DefinitionPaths::TerrainId(source).empty();
        if (!generated && source.extension() != ".glb")
        {
            return false;
        }
        if (ImGui::Button(generated ? Label("Quick Edit...") : Label("Terrain Edit...")))
        {
            mesh.reset();
            error.clear();
            try
            {
                if (generated)
                {
                    document = TerrainDocument::Open(paths, paths.Source(model));
                    Start(document.desc.grid);
                }
                else
                {
                    mesh = std::make_unique<TerrainMesh>(paths.Resolve(model));
                }
                // 16 ビットのインデックスを使い、描画途中で基準頂点を変えられない環境ではプレビューの規模を制限する。
                if (sizeof(ImDrawIdx) == 2 && !(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasVtxOffset)
                    && !generated && mesh->triangles.size() > 54000)
                {
                    throw std::runtime_error(Tr("Terrain preview exceeds 18,000 triangles on this renderer."));
                }
                radius = std::max(mesh->high.x-mesh->low.x,mesh->high.z-mesh->low.z)*.07f;
                std::snprintf(name,sizeof name,"%s_Edit",(generated ? DefinitionPaths::TerrainId(source) : source.stem().string()).c_str());
                tool = TerrainMesh::RaiseLower;
                lower = false;
                level = 0;
            }
            catch (const std::exception& ex)
            {
                mesh.reset();
                error = ex.what();
            }
            ImGui::OpenPopup(Label("Terrain Edit"));
        }
        if (!ImGui::BeginPopupModal(Label("Terrain Edit"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            return false;
        }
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
            if (!compact)
            {
                ImGui::SameLine();
            }
            ImGui::BeginGroup();
            ImGui::PushItemWidth(165);
            ImGui::TextUnformatted(source.filename().string().c_str());
            BrushControls(false);
            ImGui::SeparatorText(generated ? Tr("Terrain asset") : Tr("Terrain GLB"));
            ImGui::InputText(generated ? DefinitionPaths::TerrainSuffix : ".glb",name,sizeof name);
            const bool valid = DefinitionPaths::ValidId(name);
            if (!valid)
            {
                ImGui::TextDisabled("%s", Tr("Use A-Z, a-z, digits and _"));
            }
            ImGui::BeginDisabled(!valid);
            bool copy = ImGui::Button(Label("Save As"));
            ImGui::EndDisabled();
            bool replace = false;
            if (generated || (mesh->EditedCopy() && source.parent_path() == DefinitionPaths::Folder(DefinitionPaths::Terrain)))
            {
                ImGui::SameLine();
                if (ImGui::Button(generated ? Label("Save...") : Label("Overwrite GLB...")))
                {
                    ImGui::OpenPopup(Label("Overwrite?"));
                }
                if (ImGui::BeginPopupModal(Label("Overwrite?"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
                {
                    ImGui::TextUnformatted(Tr("This is applied to every scene that shares this terrain."));
                    replace = ImGui::Button(Label("Overwrite"));
                    ImGui::SameLine();
                    if (ImGui::Button(Label("Back")) || replace)
                    {
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }
            }
            ImGui::TextDisabled("%s", Tr("Save and restart to apply."));
            if (copy || replace)
            {
                try
                {
                    const auto target = replace ? source : generated ? DefinitionPaths::TerrainFile(name)
                        : DefinitionPaths::TerrainMesh(name);
                    if (generated)
                    {
                        document.desc.grid.heights = mesh->Heights();
                        if (replace)
                        {
                            document.Save(paths, paths.Resolve(target));
                        }
                        else
                        {
                            document.SaveAs(paths, paths.Resolve(target));
                        }
                    }
                    else
                    {
                        mesh->Save(paths, paths.Resolve(target),replace);
                    }
                    model = target.generic_string();
                    saved = true;
                }
                catch (const std::exception& ex)
                {
                    error = ex.what();
                }
            }
            ImGui::PopItemWidth();
            ImGui::EndGroup();
        }
        if (!error.empty())
        {
            ImGui::PushTextWrapPos(440);
            ImGui::TextColored(toy::kit::gear::theme::Warning(),"%s",error.c_str());
            ImGui::PopTextWrapPos();
        }
        if (saved || ImGui::Button(Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            mesh.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return saved;
    }
};
} // namespace toy::kit::gear
