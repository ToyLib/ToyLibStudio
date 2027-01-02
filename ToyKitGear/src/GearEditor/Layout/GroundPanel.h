#pragma once

#include "KitScene/IScene.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Theme.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include "LayoutDraft.h"
#include "LayoutRotation.h"
#include "TerrainEditor.h"
#include "Environment/OceanComponent.h"
#include <algorithm>
#include <array>

namespace toy::kit::gear
{
class GroundPanel
{
public:
    bool Draw(LayoutDraft& draft, const DefinitionPaths& paths, IScene& scene, AssetManager& assets)
    {
        bool dirty = AddGroundMenu(draft,paths);
        ImGui::SameLine();
        ImGui::BeginDisabled(draft.desc.grounds.empty());
        if (ImGui::Button(Label("Duplicate")))
        {
            draft.AddGround(draft.desc.grounds[draft.groundIndex]);
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Duplicates the placement. The referenced asset is shared."));
        ImGui::SameLine();
        if (toy::kit::gear::editor::DangerButton(Label("Remove")))
        {
            if (auto* preview = OceanPreview(draft,draft.groundIndex,scene))
            {
                preview->ClearPreview();
            }
            draft.RemoveGround();
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Removes the selected terrain from the stage. The file remains."));
        ImGui::EndDisabled();
        if (draft.desc.grounds.empty())
        {
            ImGui::TextDisabled("%s", Tr("No ground. Use + Add to place one."));
            return dirty;
        }
        GroundList(draft,dirty);
        ImGui::TextWrapped("%s", Tr("Save and restart to apply terrain changes. Existing oceans preview live."));
        for (size_t i = 0; i < draft.desc.grounds.size(); ++i)
        {
            auto& entry = draft.desc.grounds[i];
            auto* preview = OceanPreview(draft,i,scene);
            if (i == draft.groundIndex)
            {
                ImGui::PushID(static_cast<int>(i));
                dirty |= GroundInspector(entry,paths,assets,preview);
                ImGui::PopID();
            }
            else if (preview && entry.ocean)
            {
                // 選択を移しても、既存の海のアニメーションと下書きの色を維持する。
                OceanControls(entry,PlaneColor(entry),preview,false);
            }
        }
        return dirty;
    }

    static void Restore(IScene& scene, const SceneLayoutDesc& layout)
    {
        for (const auto& ground : layout.grounds)
        {
            if (auto* ocean = scene.GetStage().FindOcean(ground))
            {
                ocean->ClearPreview();
            }
        }
    }

private:
    TerrainEditor mTerrainEditor;

    static OceanComponent* OceanPreview(const LayoutDraft& draft, size_t i, IScene& scene)
    {
        const auto* source = i < draft.groundSources.size() ? draft.groundSources[i] : nullptr;
        return source && source->ocean ? scene.GetStage().FindOcean(*source) : nullptr;
    }

    bool AddGroundMenu(LayoutDraft& draft, const DefinitionPaths& paths)
    {
        if (ImGui::Button(Label("+ Add")))
        {
            ImGui::OpenPopup(Label("Add ground"));
        }
        if (!ImGui::BeginPopup(Label("Add ground")))
        {
            return false;
        }
        const auto count = draft.desc.grounds.size();
        for (bool terrain : {true,false})
        {
            if (!ImGui::BeginMenu(terrain ? Label("Terrain") : Label("Mesh")))
            {
                continue;
            }
            std::string file;
            if (AssetChoices(paths,file,terrain))
            {
                draft.AddGround(terrain ? GroundDesc{.terrain=file} : GroundDesc{.model=file});
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        for (bool ocean : {false,true})
        {
            if (ImGui::MenuItem(ocean ? Label("Ocean") : Label("Plane")))
            {
                GroundDesc entry{.planeSize=2000.f};
                if (ocean)
                {
                    entry.ocean = true;
                }
                draft.AddGround(std::move(entry));
            }
        }
        ImGui::EndPopup();
        return count != draft.desc.grounds.size();
    }

    static void GroundList(LayoutDraft& draft, bool reveal)
    {
        const auto rows = std::min<size_t>(draft.desc.grounds.size(),5);
        const float height = ImGui::GetTextLineHeightWithSpacing()*rows + ImGui::GetStyle().FramePadding.y*2;
        if (!ImGui::BeginListBox("##GroundList",{-1,height}))
        {
            return;
        }
        for (size_t i = 0; i < draft.desc.grounds.size(); ++i)
        {
            const auto& entry = draft.desc.grounds[i];
            const bool plane = entry.planeSize.has_value();
            const bool terrain = !entry.terrain.empty();
            const char* type = plane ? (entry.ocean ? Tr("Ocean") : Tr("Plane"))
                                     : (terrain ? Tr("Terrain") : Tr("Mesh"));
            const auto& path = terrain ? entry.terrain : entry.model;
            auto name = std::filesystem::path(path).filename();
            if (terrain)
            {
                name = DefinitionPaths::TerrainId(name);
            }
            const auto pos = std::array<float,3>{entry.position.x,entry.position.y,entry.position.z};
            ImGui::PushID(static_cast<int>(i));
            const bool selected = draft.groundIndex == i;
            const auto start = ImGui::GetCursorPosX();
            if (ImGui::Selectable("##ground",selected))
            {
                draft.groundIndex = i;
            }
            if (selected && reveal)
            {
                ImGui::SetScrollHereY();
            }
            if (ImGui::IsItemHovered())
            {
                if (plane)
                {
                    ImGui::SetTooltip(Tr("%s\nPosition X/Z  %.2f, %.2f\nHeight  %.2f"),type,pos[0],pos[2],pos[1]);
                }
                else
                {
                    ImGui::SetTooltip(Tr("%s\nPosition  %.2f, %.2f, %.2f"),path.c_str(),pos[0],pos[1],pos[2]);
                }
            }
            ImGui::SameLine(start+4);
            ImGui::TextDisabled("%zu",i+1);
            ImGui::SameLine(start+ImGui::GetFontSize()*2.4f);
            ImGui::TextUnformatted(type);
            ImGui::SameLine(start+ImGui::GetFontSize()*8);
            if (plane)
            {
                ImGui::Text("%.1f x %.1f",*entry.planeSize,*entry.planeSize);
            }
            else
            {
                ImGui::TextUnformatted(name.string().c_str());
            }
            ImGui::PopID();
        }
        ImGui::EndListBox();
    }

    static std::array<float, 3> PlaneColor(const GroundDesc& entry)
    {
        const auto rgb = entry.ResolvePlaneColor();
        return {rgb.x, rgb.y, rgb.z};
    }

    // 地面の種類に応じて形状、衝突、移動範囲への参加を編集する。
    bool GroundInspector(GroundDesc& entry, const DefinitionPaths& paths, AssetManager& assets,
                         OceanComponent* preview)
    {
        bool dirty = false;
        const bool plane = entry.planeSize.has_value();
        bool ocean = plane && entry.ocean;
        if (plane)
        {
            auto position = std::array<float, 3>{entry.position.x, entry.position.y, entry.position.z};
            float xz[] = {position[0], position[2]};
            bool moved = ImGui::DragFloat2(Label("Position X/Z"), xz, .1f);
            ImGui::SetItemTooltip("%s", Tr("Center of the horizontal plane (X, Z)."));
            moved |= ImGui::DragFloat(Label("Height"), &position[1], .1f);
            ImGui::SetItemTooltip("%s", ocean ? Tr("Sea level (world Y).") : Tr("Plane height (world Y)."));
            if (moved)
            {
                entry.position = Vector3(xz[0], position[1], xz[1]);
                dirty = true;
            }
            float size = *entry.planeSize;
            if (ImGui::DragFloat(Label("Plane Size"), &size, .5f, .001f, std::numeric_limits<float>::max(),
                                 "%.3f", ImGuiSliderFlags_AlwaysClamp))
            {
                entry.planeSize = size;
                dirty = true;
            }
            if (ImGui::Checkbox(Label("Ocean"), &ocean))
            {
                entry.ocean = ocean;
                dirty = true;
            }
            const bool defaultFloor = GroundDesc{.ocean = ocean}.ResolveCameraFloor();
            const char* floors[] = {defaultFloor ? Tr("Default (On)") : Tr("Default (Off)"), Tr("On"), Tr("Off")};
            int floorMode = !entry.cameraFloor ? 0 : *entry.cameraFloor ? 1 : 2;
            if (ImGui::Combo(Label("Camera Floor"), &floorMode, floors, 3))
            {
                entry.cameraFloor = floorMode == 0 ? std::nullopt : std::optional<bool>(floorMode == 1);
                dirty = true;
            }
            ImGui::SetItemTooltip("%s", Tr("Keeps the Orbit / Follow camera above the plane within its area. Does not affect Walkable."));
            auto color = PlaneColor(entry);
            bool customColor = entry.planeColor.has_value();
            if (ImGui::Checkbox(Label("Override Color"), &customColor))
            {
                if (customColor)
                {
                    entry.planeColor = Vector3(color[0], color[1], color[2]);
                }
                else
                {
                    entry.planeColor.reset();
                    color = PlaneColor(entry);
                }
                dirty = true;
            }
            ImGui::BeginDisabled(!customColor);
            if (ImGui::ColorEdit3(ocean ? Label("Deep Color") : Label("Color"), color.data()))
            {
                entry.planeColor = Vector3(color[0], color[1], color[2]);
                dirty = true;
            }
            ImGui::EndDisabled();
            if (ocean)
            {
                if (OceanControls(entry, color, preview, true))
                {
                    dirty = true;
                }
            }
            else if (preview)
            {
                preview->ClearPreview();
            }
        }
        else
        {
            const bool generated = !entry.terrain.empty();
            auto& model = generated ? entry.terrain : entry.model;
            const bool picked = generated ? AssetPicker(paths,Label("Terrain"),model,true) : AssetPicker(paths,Label("Mesh"),model,false);
            const bool saved = mTerrainEditor.Draw(paths, model);
            if (saved && !generated)
            {
                assets.InvalidateMesh(model);
            }
            if (picked || saved)
            {

                dirty = true;
            }
            std::error_code ec;
            if (!std::filesystem::is_regular_file(paths.Resolve(model), ec))
            {
                ImGui::TextColored(toy::kit::gear::theme::Error(), Tr("Missing ground: %s"), model.c_str());
            }
        }
        auto vector = [&](const char* label, Vector3& value, float speed, bool scale = false) {
            std::array<float, 3> v{value.x, value.y, value.z};
            if (ImGui::DragFloat3(label, v.data(), speed, scale ? .001f : 0.f,
                                  scale ? std::numeric_limits<float>::max() : 0.f, "%.3f",
                                  scale ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None))
            {
                value = Vector3(v[0], v[1], v[2]);
                dirty = true;
            }
        };
        if (!plane)
        {
            vector(Label("Position"), entry.position, .1f);
            dirty |= EditLayoutRotation(entry.rotation);
            ImGui::SetItemTooltip("%s", Tr("Rotation around the X, Y and Z axes, in degrees."));
            float uniform = entry.scale;
            if (ImGui::DragFloat(Label("Scale"), &uniform, .01f, .001f, std::numeric_limits<float>::max(),
                                  "%.3f", ImGuiSliderFlags_AlwaysClamp))
            {
                entry.scale = uniform;
                dirty = true;
            }
            vector(Label("Axis scale"), entry.axisScale, .01f, true);
            ImGui::SetItemTooltip("%s", Tr("Scale per axis. 1 is the original size."));
        }
        const GroundDesc defaults{.ocean = ocean};
        const char* collisions[] = {defaults.ResolveCollision() ? Tr("Default (On)") : Tr("Default (Off)"), Tr("On"), Tr("Off")};
        int collision = !entry.collision ? 0 : *entry.collision ? 1 : 2;
        if (ImGui::Combo(Label("Walkable"), &collision, collisions, 3))
        {
            if (collision == 0)
            {
                entry.collision.reset();
            }
            else
            {
                entry.collision = collision == 1;
            }
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Lets actors stand on this terrain."));
        const char* areas[] = {Tr("Default (Off)"), Tr("Auto"), Tr("Off")};
        int area = !entry.autoPlayArea ? 0 : *entry.autoPlayArea ? 1 : 2;
        if (ImGui::Combo(Label("Play Area"), &area, areas, 3))
        {
            if (area == 0)
            {
                entry.autoPlayArea.reset();
            }
            else
            {
                entry.autoPlayArea = area == 1;
            }
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Computes the range around all Auto terrain at restart, even with Walkable off. Choose Off to exclude sea or scenery."));
        return dirty;
    }

    // 海面の描画に使うパラメーターを編集し、プレビューを更新する必要があるか返す。
    static bool OceanControls(GroundDesc& entry, const std::array<float, 3>& deep,
                              OceanComponent* preview, bool visible)
    {
        bool dirty = false;
        auto& sea = entry.oceanSettings;
        auto shallow = std::array<float, 3>{
            sea.shallowColor.x, sea.shallowColor.y, sea.shallowColor.z};
        if (visible && ImGui::ColorEdit3(Label("Shallow Color"), shallow.data()))
        {
            sea.shallowColor = Vector3(shallow[0], shallow[1], shallow[2]);
            dirty = true;
        }
        auto slider = [&](const char* label, float& value,
                          float min, float max, const char* format = "%.2f") {
            if (visible && ImGui::SliderFloat(label, &value, min, max, format, ImGuiSliderFlags_AlwaysClamp))
            {
                dirty = true;
            }
        };
        slider(Label("Wave Strength"), sea.waveStrength, 0.f, 1.f);
        slider(Label("Wave Speed"), sea.waveSpeed, 0.f, 4.f);
        if (visible)
        {
            ImGui::SetItemTooltip("%s", Tr("0 stops the waves."));
        }
        slider(Label("Wave Scale"), sea.waveScale, .05f, 5.f);
        if (visible)
        {
            ImGui::SetItemTooltip("%s", Tr("Larger values put waves closer together."));
        }
        slider(Label("Wind Angle (deg)"), sea.windAngle, -180.f, 180.f, "%.0f");
        if (visible)
        {
            ImGui::SetItemTooltip("%s", Tr("Direction the waves travel. 0° is +X, 90° is +Z, −90° is −Z."));
        }
        slider(Label("Reflection"), sea.reflectionStrength, 0.f, 1.f);
        slider(Label("Sun Glitter"), sea.sunGlitterStrength, 0.f, 4.f);

        auto toggle = [&](const char* label, bool& value) {
            if (visible && ImGui::Checkbox(label, &value))
            {
                dirty = true;
            }
        };
        auto& shore = sea.shore;
        toggle(Label("Depth Color"), shore.depthColor);
        if (visible)
        {
            ImGui::BeginDisabled(!shore.depthColor);
        }
        slider(Label("Depth Range"), shore.depthRange, .05f, 30.f);
        if (visible)
        {
            ImGui::SetItemTooltip("%s", Tr("The deep color is reached at this depth."));
        }
        if (visible)
        {
            ImGui::EndDisabled();
        }
        toggle(Label("Shore Foam"), shore.foamEnabled);
        if (visible)
        {
            ImGui::BeginDisabled(!shore.foamEnabled);
        }
        slider(Label("Foam Width"), shore.foamWidth, .01f, 5.f);
        if (visible)
        {
            ImGui::SetItemTooltip("%s", Tr("Depth the foam reaches. It spreads on gentle slopes."));
        }
        slider(Label("Foam Strength"), shore.foamStrength, 0.f, 1.f);
        slider(Label("Foam Speed"), shore.foamSpeed, 0.f, 4.f);
        auto foam = std::array<float, 3>{
            shore.foamColor.x, shore.foamColor.y, shore.foamColor.z};
        if (visible && ImGui::ColorEdit3(Label("Foam Color"), foam.data()))
        {
            shore.foamColor = Vector3(foam[0], foam[1], foam[2]);
            dirty = true;
        }

        if (visible)
        {
            ImGui::EndDisabled();
        }
        if (visible && preview && !preview->HasHeightMap() && (shore.depthColor || shore.foamEnabled))
        {
            ImGui::TextWrapped("%s", Tr("Foam and depth color need a terrain model."));
        }

        if (preview)
        {
            OceanPayload surface;
            surface.deepColor = Vector3(deep[0], deep[1], deep[2]);
            surface.shallowColor = Vector3(shallow[0], shallow[1], shallow[2]);
            surface.waveStrength = sea.waveStrength;
            surface.waveScale = sea.waveScale;
            surface.wind = sea.WindDirection();
            surface.reflection = sea.reflectionStrength;
            surface.glitter = sea.sunGlitterStrength;
            const float dt = ImGui::GetIO().DeltaTime;
            preview->PreviewSurface(surface, dt * sea.waveSpeed, shore, dt);
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("Save and restart to create this ocean."));
        }
        return dirty;
    }

    std::vector<std::string> mTerrains, mMeshes;

    bool AssetPicker(const DefinitionPaths& paths, const char* label, std::string& selected, bool terrain)
    {
        if (!ImGui::BeginCombo(label,selected.c_str()))
        {
            return false;
        }
        const bool changed = AssetChoices(paths,selected,terrain);
        ImGui::EndCombo();
        return changed;
    }

    bool AssetChoices(const DefinitionPaths& paths, std::string& selected, bool terrain)
    {
        auto& files = terrain ? mTerrains : mMeshes;
        if (ImGui::IsWindowAppearing())
        {
            files = terrain ? ListTerrains(paths) : paths.Meshes(paths.Enabled() ? DefinitionPaths::Terrain : nullptr);
            if (!terrain && !paths.Enabled())
            {
                std::stable_partition(files.begin(),files.end(),[](const auto& path) {
                    return path.starts_with("Terrain/");
                });
            }
        }
        if (files.empty())
        {
            ImGui::TextDisabled("%s",terrain ? Tr("Create an asset in Terrain Designer.") : Tr("No terrain meshes found"));
        }
        bool changed = false;
        for (const auto& file : files)
        {
            if (ImGui::Selectable(file.c_str(),selected == file))
            {
                changed = selected != file;
                selected = file;
            }
            if (selected == file)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        return changed;
    }
};
}
