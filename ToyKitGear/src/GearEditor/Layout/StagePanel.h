#pragma once

#include "Environment/OceanComponent.h"
#include "KitScene/IScene.h"
#include "LayoutDraft.h"
#include "LayoutRotation.h"
#include "TerrainEditor.h"
#include "KitStudio/GearPaths.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <limits>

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
    bool Draw(LayoutDraft& draft, const GearPaths& paths, IScene& scene, AssetManager& assets)
    {
        bool dirty = BackgroundControls(draft.desc.background2D, paths, scene);
        dirty |= EditPostEffect(draft.desc.postEffect, scene.GetPostEffect());
        if (ImGui::CollapsingHeader("Name board"))
        {
            auto& board = draft.desc.nameBoard;
            bool changed = ImGui::DragFloat("Max Distance", &board.maxDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(board.maxDistance <= 0);
            changed |= ImGui::DragFloat("Fade Distance", &board.fadeDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            if (changed)
            {
                dirty = true;
            }
            ImGui::TextWrapped("0 max = always visible. Characters with custom distances are unaffected.");
        }
        scene.GetStage().ApplyNameBoardDistance(draft.desc.nameBoard);
        ImGui::SeparatorText("Play Area");
        if (const auto& area = scene.GetStage().GetPlayArea())
        {
            ImGui::TextDisabled("Current X [%.1f, %.1f]  Z [%.1f, %.1f]",
                                area->min.x, area->max.x, area->min.z, area->max.z);
        }
        else
        {
            ImGui::TextDisabled("Current bounds: none");
        }
        bool custom = draft.desc.playArea.has_value();
        if (ImGui::Checkbox("Custom bounds", &custom))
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
        ImGui::SetItemTooltip("地形から計算した範囲を上書きします。Layout の Top View で確認できます。");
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
            corner("Min X/Z", draft.desc.playArea->min);
            corner("Max X/Z", draft.desc.playArea->max);
            if (!draft.desc.playArea->Valid())
            {
                ImGui::TextColored({1,.5f,.3f,1}, "Min must be less than Max on both axes.");
            }
        }
        if (custom)
        {
            ImGui::TextDisabled("Custom bounds override Ground Auto.");
        }
        else
        {
            for (size_t i = 0; i < draft.desc.grounds.size(); ++i)
            {
                const auto& entry = draft.desc.grounds[i];
                if (entry.ocean && entry.autoPlayArea.value_or(false))
                {
                    ImGui::TextColored({1,.75f,.35f,1},"Ground %zu: Auto includes the entire ocean.",i+1);
                }
            }
        }
        ImGui::SeparatorText("Ground");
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
    TerrainEditor terrainEditor;
    std::optional<PostEffectPlayback> previewPost;

    static OceanComponent* OceanPreview(const LayoutDraft& draft, size_t i, IScene& scene)
    {
        const auto* source = i < draft.groundSources.size() ? draft.groundSources[i] : nullptr;
        return source && source->ocean ? scene.GetStage().FindOcean(*source) : nullptr;
    }

    bool AddGroundMenu(LayoutDraft& draft, const GearPaths& paths)
    {
        if (ImGui::Button("+ Add"))
        {
            ImGui::OpenPopup("Add ground");
        }
        if (!ImGui::BeginPopup("Add ground"))
        {
            return false;
        }
        const auto count = draft.desc.grounds.size();
        for (bool terrain : {true,false})
        {
            if (!ImGui::BeginMenu(terrain ? "Terrain" : "Mesh"))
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
            if (ImGui::MenuItem(ocean ? "Ocean" : "Plane"))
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
            const char* type = plane ? (entry.ocean ? "Ocean" : "Plane")
                                     : (terrain ? "Terrain" : "Mesh");
            const auto& path = terrain ? entry.terrain : entry.model;
            auto name = std::filesystem::path(path).filename();
            if (terrain)
            {
                name = name.stem().stem();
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
                    ImGui::SetTooltip("%s\nPosition X/Z  %.2f, %.2f\nHeight  %.2f",type,pos[0],pos[2],pos[1]);
                }
                else
                {
                    ImGui::SetTooltip("%s\nPosition  %.2f, %.2f, %.2f",path.c_str(),pos[0],pos[1],pos[2]);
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

    bool Grounds(LayoutDraft& draft, const GearPaths& paths, IScene& scene, AssetManager& assets)
    {
        bool dirty = AddGroundMenu(draft,paths);
        ImGui::SameLine();
        ImGui::BeginDisabled(draft.desc.grounds.empty());
        if (ImGui::Button("Duplicate"))
        {
            draft.AddGround(draft.desc.grounds[draft.groundIndex]);
            dirty = true;
        }
        ImGui::SetItemTooltip("配置を複製します。参照先のアセットは共有します。");
        ImGui::SameLine();
        if (ImGui::Button("Remove"))
        {
            if (auto* preview = OceanPreview(draft,draft.groundIndex,scene))
            {
                preview->ClearPreview();
            }
            draft.RemoveGround();
            dirty = true;
        }
        ImGui::SetItemTooltip("選択した地形をステージから外します。ファイルは残ります。");
        ImGui::EndDisabled();
        if (draft.desc.grounds.empty())
        {
            ImGui::TextDisabled("No ground. Use + Add to place one.");
            return dirty;
        }
        GroundList(draft,dirty);
        ImGui::TextWrapped("Save JSON + restart to apply terrain changes. Existing oceans preview live.");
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
    bool GroundInspector(GroundDesc& entry, const GearPaths& paths, AssetManager& assets,
                         OceanComponent* preview)
    {
        bool dirty = false;
        const bool plane = entry.planeSize.has_value();
        bool ocean = plane && entry.ocean;
        if (plane)
        {
            auto position = std::array<float, 3>{entry.position.x, entry.position.y, entry.position.z};
            float xz[] = {position[0], position[2]};
            bool moved = ImGui::DragFloat2("Position X/Z", xz, .1f);
            ImGui::SetItemTooltip("水平面の中心座標（X、Z）です。");
            moved |= ImGui::DragFloat("Height", &position[1], .1f);
            ImGui::SetItemTooltip(ocean ? "海面の高さ（ワールド Y）です。" : "平面の高さ（ワールド Y）です。");
            if (moved)
            {
                entry.position = Vector3(xz[0], position[1], xz[1]);
                dirty = true;
            }
            float size = *entry.planeSize;
            if (ImGui::DragFloat("Plane Size", &size, .5f, .001f, std::numeric_limits<float>::max(),
                                 "%.3f", ImGuiSliderFlags_AlwaysClamp))
            {
                entry.planeSize = size;
                dirty = true;
            }
            if (ImGui::Checkbox("Ocean", &ocean))
            {
                entry.ocean = ocean;
                dirty = true;
            }
            const bool defaultFloor = GroundDesc{.ocean = ocean}.ResolveCameraFloor();
            const char* floors[] = {defaultFloor ? "Default (On)" : "Default (Off)", "On", "Off"};
            int floorMode = !entry.cameraFloor ? 0 : *entry.cameraFloor ? 1 : 2;
            if (ImGui::Combo("Camera Floor", &floorMode, floors, 3))
            {
                entry.cameraFloor = floorMode == 0 ? std::nullopt : std::optional<bool>(floorMode == 1);
                dirty = true;
            }
            ImGui::SetItemTooltip("平面の範囲内で Orbit / Follow の視点を平面より上に保ちます。Collision には影響しません。");
            auto color = PlaneColor(entry);
            bool customColor = entry.planeColor.has_value();
            if (ImGui::Checkbox("Override Color", &customColor))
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
            if (ImGui::ColorEdit3(ocean ? "Deep Color" : "Color", color.data()))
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
            const bool picked = generated ? AssetPicker(paths,"Terrain",model,true) : AssetPicker(paths,"Mesh",model,false);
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
                ImGui::TextColored({1, .5f, .4f, 1}, "Missing ground: %s", model.c_str());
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
            vector("Position", entry.position, .1f);
            dirty |= EditLayoutRotation(entry.rotation);
            ImGui::SetItemTooltip("X、Y、Z 軸まわりの回転角を度単位で指定します。");
            float uniform = entry.scale;
            if (ImGui::DragFloat("Scale", &uniform, .01f, .001f, std::numeric_limits<float>::max(),
                                  "%.3f", ImGuiSliderFlags_AlwaysClamp))
            {
                entry.scale = uniform;
                dirty = true;
            }
            vector("Axis scale", entry.axisScale, .01f, true);
            ImGui::SetItemTooltip("各軸の倍率を指定します。1 が元のサイズです。");
        }
        const GroundDesc defaults{.ocean = ocean};
        const char* collisions[] = {defaults.ResolveCollision() ? "Default (On)" : "Default (Off)", "On", "Off"};
        int collision = !entry.collision ? 0 : *entry.collision ? 1 : 2;
        if (ImGui::Combo("Collision", &collision, collisions, 3))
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
        ImGui::SetItemTooltip("この地形の当たり判定を有効にします。");
        const char* areas[] = {defaults.ResolveAutoPlayArea() ? "Default (Auto)" : "Default (None)", "Auto", "None"};
        int area = !entry.autoPlayArea ? 0 : *entry.autoPlayArea ? 1 : 2;
        if (ImGui::Combo("Play Area", &area, areas, 3))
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
        ImGui::SetItemTooltip("Auto の全地形を囲む範囲を再起動時に計算します。Collision がオフでも対象です。海や遠景を除くには None を選びます。");
        return dirty;
    }

    // 選択した画面効果の種類に応じて、パラメーターと再生方法を編集する。
    bool EditPostEffect(ScenePostEffectSettings& stages, ScenePostEffect& effect)
    {
        const bool open = ImGui::CollapsingHeader("Post Effect");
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
            ImGui::TextWrapped("A runtime effect is active. Edits and saves apply to the base effect.");
        }
        if (ImGui::Button("Swap Stages"))
        {
            std::swap(stages[0], stages[1]);
            dirty = true;
            playback.RestartStage(0);
            playback.RestartStage(1);
        }
        ImGui::SetItemTooltip("2つの画面効果の適用順を入れ替え、両方を再生し直します。");
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
        {
            stages = {};
            dirty = true;
            playback.RestartStage(0);
            playback.RestartStage(1);
        }

        ImGui::SetItemTooltip("両方の画面効果を初期化します。");
        for (size_t i = 0; i < stages.size(); ++i)
        {
            auto& s = stages[i];
            int type = static_cast<int>(s.effect.type);
            ImGui::PushID(static_cast<int>(i));
            ImGui::SeparatorText(i == 0 ? "Stage 0" : "Stage 1");
            bool changed = ImGui::Combo("Type", &type, PostEffectNames, IM_ARRAYSIZE(PostEffectNames));
            s.effect.type = static_cast<PostEffectType>(type);
            if (s.effect.type != PostEffectType::None)
            {
                changed |= ImGui::Checkbox("Animate", &s.animate);
                ImGui::SetItemTooltip("時間に合わせて画面効果の強さを変化させます。");
                auto strength = [](const char* label, float& value) {
                    return ImGui::SliderFloat(label, &value, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                };
                if (s.animate)
                {
                    changed |= strength("Start", s.start);
                    changed |= strength("End", s.end);
                    changed |= ImGui::DragFloat("Duration", &s.duration, 0.05f, 0.01f, 3600,
                                                "%.2f sec", ImGuiSliderFlags_AlwaysClamp);
                    changed |= ImGui::Checkbox("Loop", &s.loop);
                    ImGui::SetItemTooltip("終了後もアニメーションを繰り返します。");
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!s.loop);
                    changed |= ImGui::Checkbox("Ping Pong", &s.pingPong);
                    ImGui::EndDisabled();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
                    {
                        ImGui::SetTooltip("Loop が有効なとき、開始値と終了値の間を往復します。");
                    }
                    if (ImGui::Button("Play"))
                    {
                        playback.RestartStage(i);
                    }
                    ImGui::SetItemTooltip("この画面効果を最初から再生します。");
                    ImGui::SameLine();
                    if (ImGui::Button("Stop"))
                    {
                        playback.StopStage(i);
                    }
                    ImGui::SetItemTooltip("この画面効果のアニメーションを停止します。");
                    ImGui::SameLine();
                    if (ImGui::Button("Reset"))
                    {
                        playback.RestartStage(i, false);
                    }
                    ImGui::SetItemTooltip("この画面効果を開始値に戻して停止します。");
                    ImGui::SameLine();
                    ImGui::Text("Now %.2f", (i == 0 ? current.stage0 : current.stage1).intensity);
                }
                else
                {
                    changed |= strength("Intensity", s.effect.intensity);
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
    bool imageLoaded = true;

    bool BackgroundControls(Background2DDesc& bg, const GearPaths& paths, IScene& scene)
    {
        ImGui::SeparatorText("Background 2D");
        ImGui::PushID("Background2D");
        bool dirty = ImGui::Checkbox("Enabled", &bg.enabled);
        if (ImGui::BeginCombo("Texture", bg.texture.empty() ? "Select image..." : bg.texture.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                const std::initializer_list<std::string_view> images = {".png", ".jpg", ".jpeg", ".bmp"};
                textures = paths.AssetFiles(GearPaths::Textures, images);
                if (paths.Enabled())
                {
                    const auto local = GearPaths(paths.Resolve("Assets")).Files(nullptr, images);
                    textures.insert(textures.end(), local.begin(), local.end());
                }
            }
            if (textures.empty())
            {
                ImGui::TextDisabled("No images found in Textures or Assets.");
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
        if (ImGui::Combo("Fit", &fit, BackgroundFitNames, IM_ARRAYSIZE(BackgroundFitNames)))
        {
            bg.fit = static_cast<BackgroundFit>(fit);
            dirty = true;
        }
        ImGui::SetItemTooltip("Cover は画面を埋め、Contain は画像全体を表示します。Stretch は縦横を別々に伸縮します。");
        if (!previewBackground || *previewBackground != bg || dirty)
        {
            imageLoaded = scene.GetStage().ApplyBackground(bg);
            previewBackground = bg;
        }
        if (!imageLoaded)
        {
            ImGui::TextColored({1,.5f,.3f,1}, "Select a readable image.");
        }
        if (bg.enabled && scene.GetEnvironment() && scene.GetEnvironment()->Settings().sky != SkyType::None)
        {
            ImGui::TextWrapped("空が背景を覆う場合は Environment の Sky を None にしてください。");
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
        if (visible && ImGui::ColorEdit3("Shallow Color", shallow.data()))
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
        slider("Wave Strength", sea.waveStrength, 0.f, 1.f);
        slider("Wave Speed", sea.waveSpeed, 0.f, 4.f);
        if (visible)
        {
            ImGui::SetItemTooltip("0 で波の動きを止めます。");
        }
        slider("Wave Scale", sea.waveScale, .05f, 5.f);
        if (visible)
        {
            ImGui::SetItemTooltip("大きくするほど波の間隔が狭くなります。");
        }
        slider("Wind Angle (deg)", sea.windAngle, -180.f, 180.f, "%.0f");
        if (visible)
        {
            ImGui::SetItemTooltip("波が進む向き。0° は +X、90° は +Z、−90° は −Z です。");
        }
        slider("Reflection", sea.reflectionStrength, 0.f, 1.f);
        slider("Sun Glitter", sea.sunGlitterStrength, 0.f, 4.f);

        auto toggle = [&](const char* label, bool& value) {
            if (visible && ImGui::Checkbox(label, &value))
            {
                dirty = true;
            }
        };
        auto& shore = sea.shore;
        toggle("Depth Color", shore.depthColor);
        if (visible)
        {
            ImGui::BeginDisabled(!shore.depthColor);
        }
        slider("Depth Range", shore.depthRange, .05f, 30.f);
        if (visible)
        {
            ImGui::SetItemTooltip("この水深で深い海の色になります。");
        }
        if (visible)
        {
            ImGui::EndDisabled();
        }
        toggle("Shore Foam", shore.foamEnabled);
        if (visible)
        {
            ImGui::BeginDisabled(!shore.foamEnabled);
        }
        slider("Foam Width", shore.foamWidth, .01f, 5.f);
        if (visible)
        {
            ImGui::SetItemTooltip("白波が届く水深。緩い斜面では広がります。");
        }
        slider("Foam Strength", shore.foamStrength, 0.f, 1.f);
        slider("Foam Speed", shore.foamSpeed, 0.f, 4.f);
        auto foam = std::array<float, 3>{
            shore.foamColor.x, shore.foamColor.y, shore.foamColor.z};
        if (visible && ImGui::ColorEdit3("Foam Color", foam.data()))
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
            ImGui::TextWrapped("白波と水深の色分けには地形モデルが必要です。");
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
            ImGui::TextDisabled("Save JSON + restart to create this ocean.");
        }
        return dirty;
    }

    std::vector<std::string> terrains, meshes;

    bool AssetPicker(const GearPaths& paths, const char* label, std::string& selected, bool terrain)
    {
        if (!ImGui::BeginCombo(label,selected.c_str()))
        {
            return false;
        }
        const bool changed = AssetChoices(paths,selected,terrain);
        ImGui::EndCombo();
        return changed;
    }

    bool AssetChoices(const GearPaths& paths, std::string& selected, bool terrain)
    {
        auto& files = terrain ? terrains : meshes;
        if (ImGui::IsWindowAppearing())
        {
            files = terrain ? TerrainAsset::List(paths) : paths.Meshes(paths.Enabled() ? GearPaths::Terrain : nullptr);
            if (!terrain && !paths.Enabled())
            {
                std::stable_partition(files.begin(),files.end(),[](const auto& path) {
                    return path.starts_with("Terrain/");
                });
            }
        }
        if (files.empty())
        {
            ImGui::TextDisabled("%s",terrain ? "Create an asset in Terrain Designer." : "No terrain meshes found");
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
