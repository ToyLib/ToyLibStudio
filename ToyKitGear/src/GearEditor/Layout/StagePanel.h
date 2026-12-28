#include "KitObject/SceneCaptureJson.h"
#pragma once

#include "GearUI/Theme.h"
#include "Environment/OceanComponent.h"
#include "KitScene/IScene.h"
#include "LayoutDraft.h"
#include "DifficultyPanel.h"
#include "LayoutRotation.h"
#include "TerrainEditor.h"
#include "KitCore/DefinitionPaths.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <limits>
#include <set>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

//=============================================================================
// StagePanel
//  地形の変更は下書きに記録し、保存後の再起動で反映する。
//  編集中の接地処理（Ground Snap）には現在のシーンの地形を使う。
//=============================================================================
class StagePanel
{
public:
    // この描画で下書きが変更されたかを返す。ファイルへの保存は呼び出し側が行う。
    bool Draw(LayoutDraft& draft, const DefinitionPaths& paths, IScene& scene, AssetManager& assets)
    {
        bool dirty = BackgroundControls(draft.desc.background2D, paths, scene);
        mDifficulty.Draw(paths);
        dirty |= EditSettings(draft.desc, paths);
        dirty |= EditStaging(draft.desc);
        dirty |= EditPostEffect(draft.desc.postEffect, scene.GetPostEffect());
        if (ImGui::CollapsingHeader(Label("Name board")))
        {
            auto& board = draft.desc.nameBoard;
            bool changed = ImGui::DragFloat(Label("Max Distance"), &board.maxDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(board.maxDistance <= 0);
            changed |= ImGui::DragFloat(Label("Fade Distance"), &board.fadeDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            if (changed)
            {
                dirty = true;
            }
            ImGui::TextWrapped("%s", Tr("0 max = always visible. Characters with custom distances are unaffected."));
        }
        scene.GetStage().ApplyNameBoardDistance(draft.desc.nameBoard);
        ImGui::SeparatorText(Tr("Play Area"));
        if (const auto& area = scene.GetStage().GetPlayArea())
        {
            ImGui::TextDisabled(Tr("Current X [%.1f, %.1f]  Z [%.1f, %.1f]"),
                                area->min.x, area->max.x, area->min.z, area->max.z);
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("Current bounds: none"));
        }
        auto& color = draft.desc.boundaryColor;
        bool visible = color.has_value();
        if (ImGui::Checkbox(Label("Show boundary"), &visible))
        {
            if (visible)
            {
                color.emplace(1.f, 1.f, 1.f);
            }
            else
            {
                color.reset();
            }
            dirty = true;
        }
        if (color)
        {
            dirty |= ImGui::ColorEdit3(Label("Boundary color"), &color->x);
        }
        bool custom = draft.desc.playArea.has_value();
        if (ImGui::Checkbox(Label("Custom bounds"), &custom))
        {
            if (custom)
            {
                draft.desc.playArea = scene.GetStage().GetPlayArea().value_or(PlayArea{Vector3(-10,0,-10), Vector3(10,0,10)});
            }
            else
            {
                draft.desc.playArea.reset();
            }
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Overrides the range computed from the terrain. Check it in Top View on Layout."));
        if (draft.desc.playArea)
        {
            auto corner = [&](const char* label, Vector3& p) {
                float xz[] = {p.x, p.z};
                if (ImGui::DragFloat2(label, xz, .1f))
                {
                    p = Vector3(xz[0], 0, xz[1]);
                    dirty = true;
                }
            };
            corner(Label("Min X/Z"), draft.desc.playArea->min);
            corner(Label("Max X/Z"), draft.desc.playArea->max);
            if (!draft.desc.playArea->Valid())
            {
                ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Min must be less than Max on both axes."));
            }
        }
        if (custom)
        {
            ImGui::TextDisabled("%s", Tr("Custom bounds override Ground Auto."));
        }
        else
        {
            for (size_t i = 0; i < draft.desc.grounds.size(); ++i)
            {
                const auto& entry = draft.desc.grounds[i];
                if (entry.ocean && entry.ResolveAutoPlayArea())
                {
                    ImGui::TextColored(toy::kit::gear::theme::Warning(),Tr("Ground %zu: Auto includes the entire ocean."),i+1);
                }
            }
        }
        ImGui::SeparatorText(Tr("Ground"));
        dirty |= Grounds(draft,paths,scene,assets);
        return dirty;
    }

    void Restore(IScene& scene, const SceneLayoutDesc& layout)
    {
        scene.GetStage().ApplyNameBoardDistance(layout.nameBoard);
        if (previewPost)
        {
            scene.GetPostEffect().Preview(std::nullopt);
            previewPost.reset();
        }
        if (previewBackground && *previewBackground != layout.background2D)
        {
            scene.GetStage().ApplyBackground(layout.background2D);
        }
        previewBackground.reset();
        for (const auto& ground : layout.grounds)
        {
            if (auto* ocean = scene.GetStage().FindOcean(ground))
            {
                ocean->ClearPreview();
            }
        }
    }

private:
    DifficultyPanel mDifficulty;

    static bool EditSettings(SceneLayoutDesc& layout, const DefinitionPaths& paths)
    {
        if (!ImGui::CollapsingHeader(Label("Scene settings")))
        {
            return false;
        }
        ImGui::TextDisabled("%s", Tr("Save and restart the scene to apply."));
        bool dirty = ImGui::Checkbox(Label("Allow pause"), &layout.allowPause);
        dirty |= ImGui::Checkbox(Label("Debug drawing"), &layout.debugDraw);

        auto& ids = layout.capturePresets;
        std::string preview;
        for (const auto& id : ids)
        {
            preview += (preview.empty() ? "" : ", ") + id;
        }
        if (ImGui::BeginCombo(Label("Capture presets"), preview.c_str()))
        {
            auto options = ListCaptureIds(paths);
            options.insert(ids.begin(), ids.end());
            for (const auto& id : options)
            {
                auto it = std::find(ids.begin(), ids.end(), id);
                if (ImGui::Selectable(id.c_str(), it != ids.end(), ImGuiSelectableFlags_NoAutoClosePopups))
                {
                    if (it == ids.end())
                    {
                        ids.push_back(id);
                    }
                    else
                    {
                        ids.erase(it);
                    }
                    dirty = true;
                }
            }
            ImGui::EndCombo();
        }
        auto& style = layout.dialogueStyle;
        bool enabled = style.has_value();
        if (ImGui::Checkbox(Label("Dialogue style"), &enabled))
        {
            if (enabled)
            {
                style.emplace();
            }
            else
            {
                style.reset();
            }
            dirty = true;
        }
        if (style)
        {
            dirty |= ImGui::DragInt(Label("Font size"), &style->fontSize, 1, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp);
            dirty |= ImGui::DragFloat(Label("Choice width"), &style->choiceWidth, 1, 1, 4096, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        }
        return dirty;
    }

    static bool EditStaging(SceneLayoutDesc& layout)
    {
        if (!ImGui::CollapsingHeader(Label("Dialogue staging")))
        {
            return false;
        }
        bool changed = false;
        auto pick = [&](const char* label, std::string& value, const auto& rows, auto member) {
            if (!ImGui::BeginCombo(Label(label), value.c_str()))
            {
                return;
            }
            for (const auto& row : rows)
            {
                const auto& id = row.*member;
                if (!id.empty() && ImGui::Selectable(id.c_str(), id == value))
                {
                    value = id;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        };
        bool fixed = layout.fixedCamera.has_value();
        ImGui::BeginDisabled(layout.staging.has_value());
        if (ImGui::Checkbox(Label("Fixed camera"), &fixed))
        {
            if (fixed)
            {
                layout.fixedCamera.emplace();
            }
            else
            {
                layout.fixedCamera.reset();
            }
            changed = true;
        }
        ImGui::EndDisabled();
        if (fixed)
        {
            pick("Opening eye", layout.fixedCamera->eye, layout.markers, &MarkerDesc::id);
            pick("Opening target", layout.fixedCamera->target, layout.markers, &MarkerDesc::id);
            return changed;
        }
        bool enabled = layout.staging.has_value();
        if (ImGui::Checkbox(Label("Stage two actors"), &enabled))
        {
            if (enabled)
            {
                layout.staging.emplace();
            }
            else
            {
                layout.staging.reset();
            }
            changed = true;
        }
        if (!enabled)
        {
            return changed;
        }
        auto& s = *layout.staging;
        pick("First role", s.first, layout.npcs, &PlacementDesc::targetId);
        pick("Second role", s.second, layout.npcs, &PlacementDesc::targetId);
        pick("Opening eye", s.eye, layout.markers, &MarkerDesc::id);
        pick("Opening target", s.target, layout.markers, &MarkerDesc::id);
        changed |= ImGui::DragFloat(Label("Camera duration (s)"), &s.duration, .05f, 0, 60, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextWrapped("%s", Tr("Choose two NPC target IDs. Set each character in the placement inspector."));
        return changed;
    }

    TerrainEditor terrainEditor;
    std::optional<PostEffectPlayback> previewPost;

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

    bool Grounds(LayoutDraft& draft, const DefinitionPaths& paths, IScene& scene, AssetManager& assets)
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
            const bool saved = terrainEditor.Draw(paths, model);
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

    // 選択した画面効果の種類に応じて、パラメーターと再生方法を編集する。
    bool EditPostEffect(ScenePostEffectSettings& stages, ScenePostEffect& effect)
    {
        const bool open = ImGui::CollapsingHeader(Label("Post Effect"));
        if (!open && !previewPost)
        {
            return false;
        }
        if (!previewPost)
        {
            previewPost.emplace();
        }
        auto& playback = *previewPost;
        effect.Preview(playback.Sample(stages, ImGui::GetIO().DeltaTime));
        if (!open)
        {
            return false;
        }

        bool dirty = false;
        const auto& current = effect.Current();
        ImGui::PushID("PostEffect");
        if (effect.HasPostEffectOverride())
        {
            ImGui::TextWrapped("%s", Tr("A runtime effect is active. Edits and saves apply to the base effect."));
        }
        if (ImGui::Button(Label("Swap Stages")))
        {
            std::swap(stages[0], stages[1]);
            dirty = true;
            playback.RestartStage(0);
            playback.RestartStage(1);
        }
        ImGui::SetItemTooltip("%s", Tr("Swaps the order of the two effects and replays both."));
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear")))
        {
            stages = {};
            dirty = true;
            playback.RestartStage(0);
            playback.RestartStage(1);
        }

        ImGui::SetItemTooltip("%s", Tr("Resets both effects."));
        for (size_t i = 0; i < stages.size(); ++i)
        {
            auto& s = stages[i];
            int type = static_cast<int>(s.effect.type);
            ImGui::PushID(static_cast<int>(i));
            ImGui::SeparatorText(i == 0 ? Tr("Stage 0") : Tr("Stage 1"));
            bool changed = ImGui::Combo(Label("Type"), &type, PostEffectNames, IM_ARRAYSIZE(PostEffectNames));
            s.effect.type = static_cast<PostEffectType>(type);
            if (s.effect.type != PostEffectType::None)
            {
                changed |= ImGui::Checkbox(Label("Animate"), &s.animate);
                ImGui::SetItemTooltip("%s", Tr("Changes the effect intensity over time."));
                auto strength = [](const char* label, float& value) {
                    return ImGui::SliderFloat(label, &value, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                };
                if (s.animate)
                {
                    changed |= strength(Label("Start##value"), s.start);
                    changed |= strength(Label("End"), s.end);
                    changed |= ImGui::DragFloat(Label("Duration"), &s.duration, 0.05f, 0.01f, 3600,
                                                Tr("%.2f sec"), ImGuiSliderFlags_AlwaysClamp);
                    changed |= ImGui::Checkbox(Label("Loop"), &s.loop);
                    ImGui::SetItemTooltip("%s", Tr("Repeats the animation after it ends."));
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!s.loop);
                    changed |= ImGui::Checkbox(Label("Ping Pong"), &s.pingPong);
                    ImGui::EndDisabled();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
                    {
                        ImGui::SetTooltip("%s", Tr("With Loop on, goes back and forth between start and end."));
                    }
                    if (ImGui::Button(Label("Play")))
                    {
                        playback.RestartStage(i);
                    }
                    ImGui::SetItemTooltip("%s", Tr("Plays this effect from the start."));
                    ImGui::SameLine();
                    if (ImGui::Button(Label("Stop")))
                    {
                        playback.StopStage(i);
                    }
                    ImGui::SetItemTooltip("%s", Tr("Stops this effect's animation."));
                    ImGui::SameLine();
                    if (ImGui::Button(Label("Reset")))
                    {
                        playback.RestartStage(i, false);
                    }
                    ImGui::SetItemTooltip("%s", Tr("Returns this effect to the start value and stops."));
                    ImGui::SameLine();
                    ImGui::Text(Tr("Now %.2f"), (i == 0 ? current.stage0 : current.stage1).intensity);
                }
                else
                {
                    changed |= strength(Label("Intensity"), s.effect.intensity);
                }
            }
            if (changed)
            {
                dirty = true;
                playback.RestartStage(i);
            }
            ImGui::PopID();
        }
        ImGui::PopID();
        return dirty;
    }

    std::vector<std::string> textures;
    std::optional<Background2DDesc> previewBackground;
    bool imageLoaded{true};

    bool BackgroundControls(Background2DDesc& bg, const DefinitionPaths& paths, IScene& scene)
    {
        ImGui::SeparatorText(Tr("Background 2D"));
        ImGui::PushID("Background2D");
        bool dirty = ImGui::Checkbox(Label("Enabled"), &bg.enabled);
        if (ImGui::BeginCombo(Label("Texture"), bg.texture.empty() ? Tr("Select image...") : bg.texture.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                const std::initializer_list<std::string_view> images = {".png", ".jpg", ".jpeg", ".bmp"};
                textures = paths.AssetFiles(DefinitionPaths::Textures, images);
                if (paths.Enabled())
                {
                    const auto local = paths.Files(nullptr, images);
                    textures.insert(textures.end(), local.begin(), local.end());
                }
            }
            if (textures.empty())
            {
                ImGui::TextDisabled("%s", Tr("No images found in Textures or Assets."));
            }
            for (const auto& file : textures)
            {
                if (ImGui::Selectable(file.c_str(), bg.texture == file))
                {
                    bg.texture = file;
                    bg.enabled = true;
                    dirty = true;
                }
                if (bg.texture == file)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        int fit = static_cast<int>(bg.fit);
        if (ImGui::Combo(Label("Fit##image"), &fit, BackgroundFitNames, IM_ARRAYSIZE(BackgroundFitNames)))
        {
            bg.fit = static_cast<BackgroundFit>(fit);
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Cover fills the screen, Contain shows the whole image, Stretch scales each axis separately."));
        if (!previewBackground || *previewBackground != bg || dirty)
        {
            imageLoaded = scene.GetStage().ApplyBackground(bg);
            previewBackground = bg;
        }
        if (!imageLoaded)
        {
            ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Select a readable image."));
        }
        if (bg.enabled && scene.GetEnvironment() && scene.GetEnvironment()->Runtime().Settings().sky != SkyType::None)
        {
            ImGui::TextWrapped("%s", Tr("If the sky covers the background, set Sky to None under Environment."));
        }
        ImGui::PopID();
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

    std::vector<std::string> terrains, meshes;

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
        auto& files = terrain ? terrains : meshes;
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

} // namespace toy::kit::gear
