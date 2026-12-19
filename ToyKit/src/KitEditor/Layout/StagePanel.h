#pragma once

#include "Environment/OceanComponent.h"
#include "KitScene/IScene.h"
#include "LayoutDraft.h"
#include "TerrainEditor.h"
#include "KitStudio/StudioPaths.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <limits>

namespace toy::kit {

//=============================================================================
// StagePanel
//  地形の変更は下書きに記録し、保存後の再起動で反映する。
//  編集中の接地処理（Ground Snap）には現在のシーンの地形を使う。
//=============================================================================
class StagePanel
{
public:
    // この描画で下書きが変更されたかを返す。ファイルへの保存は呼び出し側が行う。
    bool Draw(LayoutDraft& draft, const StudioPaths& paths, IScene& scene, AssetManager& assets)
    {
        bool dirty = BackgroundControls(draft.background2D, paths, scene);
        dirty |= EditPostEffect(draft.postEffect, scene.GetPostEffect());
        if (ImGui::CollapsingHeader("Name board"))
        {
            auto& board = draft.nameBoard;
            bool changed = ImGui::DragFloat("Max Distance", &board.maxDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(board.maxDistance <= 0);
            changed |= ImGui::DragFloat("Fade Distance", &board.fadeDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            if (changed) dirty = true;
            ImGui::TextWrapped("0 max = always visible. Characters with custom distances are unaffected.");
        }
        scene.GetStage().ApplyNameBoardDistance(draft.nameBoard);
        ImGui::SeparatorText("Play Area");
        bool custom = draft.playArea.has_value();
        if (ImGui::Checkbox("Custom bounds", &custom))
        {
            if (custom)
                draft.playArea = scene.GetStage().GetPlayArea().value_or(PlayArea{Vector3(-10,0,-10), Vector3(10,0,10)});
            else
                draft.playArea.reset();
            dirty = true;
        }
        ImGui::SetItemTooltip("地形から計算した範囲を上書きします。Layout の Top View で確認できます。");
        if (draft.playArea)
        {
            auto corner = [&](const char* label, Vector3& p) {
                float xz[] = {p.x, p.z};
                if (ImGui::DragFloat2(label, xz, .1f))
                {
                    p = Vector3(xz[0], 0, xz[1]);
                    dirty = true;
                }
            };
            corner("Min X/Z", draft.playArea->min);
            corner("Max X/Z", draft.playArea->max);
            if (!draft.playArea->Valid())
                ImGui::TextColored({1,.5f,.3f,1}, "Min must be less than Max on both axes.");
        }
        ImGui::SeparatorText("Ground");
        ImGui::TextWrapped("Save JSON + restart to apply terrain changes. Existing oceans preview live.");
        for (size_t i = 0; i < draft.grounds.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& entry = draft.grounds[i];
            const bool plane = entry.contains("planeSize");
            bool ocean = plane && entry.value("ocean", false);
            const auto* source = i < draft.groundSources.size() ? draft.groundSources[i] : nullptr;
            auto* preview = source ? scene.GetStage().FindOcean(*source) : nullptr;
            if (plane)
            {
                float size = entry.at("planeSize").get<float>();
                if (ImGui::DragFloat("Plane Size", &size, .5f, .001f, std::numeric_limits<float>::max(),
                                     "%.3f", ImGuiSliderFlags_AlwaysClamp))
                {
                    entry["planeSize"] = size;
                    dirty = true;
                }
                if (ImGui::Checkbox("Ocean", &ocean))
                {
                    entry["ocean"] = ocean;
                    dirty = true;
                }
                const std::array<float, 3> initial = ocean
                    ? std::array<float, 3>{.015f, .12f, .26f}
                    : std::array<float, 3>{1, 1, 1};
                auto color = entry.value("color", initial);
                if (ImGui::ColorEdit3(ocean ? "Deep Color" : "Color", color.data()))
                {
                    entry["color"] = color;
                    dirty = true;
                }
                if (ocean)
                {
                    if (OceanControls(entry, color, preview)) dirty = true;
                }
                else if (preview)
                {
                    preview->ClearPreview();
                }
            }
            else
            {
                auto model = entry.at("model").get<std::string>();
                const bool picked = MeshPicker(paths, "Mesh", model);
                const bool saved = terrainEditor.Draw(paths, model);
                if (saved) assets.InvalidateMesh(model);
                if (picked || saved)
                {
                    entry["model"] = model;
                    dirty = true;
                }
                std::error_code ec;
                if (!std::filesystem::is_regular_file(paths.Resolve(model), ec))
                {
                    ImGui::TextColored({1, .5f, .4f, 1}, "Missing mesh: %s", model.c_str());
                }
            }
            auto vector = [&](const char* label, const char* key, float speed, bool scale = false) {
                const float initial = scale ? 1.f : 0.f;
                std::array<float, 3> v{initial, initial, initial};
                if (entry.contains(key))
                {
                    entry.at(key).get_to(v);
                }
                if (ImGui::DragFloat3(label, v.data(), speed, scale ? .001f : 0.f,
                                      scale ? std::numeric_limits<float>::max() : 0.f, "%.3f",
                                      scale ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None))
                {
                    entry[key] = v;
                    dirty = true;
                }
            };
            vector("Position", "position", .1f);
            if (!plane)
            {
                vector("Rotation (deg)", "rotation", 1);
                ImGui::SetItemTooltip("X、Y、Z 軸まわりの回転角を度単位で指定します。");
                vector("Scale", "scale", .01f, true);
                ImGui::SetItemTooltip("各軸の倍率を指定します。1 が元のサイズです。");
            }
            bool collision = entry.value("collision", !ocean);
            if (ImGui::Checkbox("Collision", &collision))
            {
                entry["collision"] = collision;
                dirty = true;
            }
            ImGui::SetItemTooltip("この地形の当たり判定を有効にします。");
            int area = entry.value("playArea", ocean ? "None" : "Auto") == "Auto" ? 0 : 1;
            if (ImGui::Combo("Play Area", &area, "Auto\0None\0"))
            {
                entry["playArea"] = area == 0 ? "Auto" : "None";
                dirty = true;
            }
            ImGui::SetItemTooltip("Auto は地形全体の外周から最大 1 単位内側を移動範囲にします。None は計算から除外します。");
            const bool remove = ImGui::Button("Remove ground");
            ImGui::SetItemTooltip("この地形をステージから外します。モデルファイルは残ります。");
            ImGui::PopID();
            ImGui::Separator();
            if (remove)
            {
                if (preview) preview->ClearPreview();
                if (i < draft.groundSources.size())
                    draft.groundSources.erase(draft.groundSources.begin() + i);
                draft.grounds.erase(draft.grounds.begin() + i);
                dirty = true;
                break;
            }
        }
        std::string model;
        if (MeshPicker(paths, draft.grounds.empty() ? "Mesh" : "+ Ground", model))
        {
            draft.grounds.push_back({{"model", model}, {"position", {0,0,0}}, {"rotation", {0,0,0}},
                                     {"scale", {1,1,1}}, {"collision", true}, {"playArea", "Auto"}});
            dirty = true;
        }
        if (ImGui::Button("+ Ground Plane"))
        {
            draft.grounds.push_back({{"planeSize", 2000.f}, {"position", {0,0,0}},
                                     {"collision", false}, {"playArea", "None"}});
            dirty = true;
        }
        ImGui::Separator();
        return dirty;
    }

    void Restore(IScene& scene, const SceneDesc& layout)
    {
        scene.GetStage().ApplyNameBoardDistance(layout.nameBoard);
        if (previewPost)
        {
            scene.GetPostEffect().Preview(std::nullopt);
            previewPost.reset();
        }
        if (previewBackground && *previewBackground != layout.background2D)
            scene.GetStage().ApplyBackground(layout.background2D);
        previewBackground.reset();
        for (const auto& ground : layout.grounds)
            if (auto* ocean = scene.GetStage().FindOcean(ground)) ocean->ClearPreview();
    }

private:
    TerrainEditor terrainEditor;
    std::optional<PostEffectPlayback> previewPost;

    bool EditPostEffect(ScenePostEffectSettings& stages, ScenePostEffect& effect)
    {
        const bool open = ImGui::CollapsingHeader("Post Effect");
        if (!open && !previewPost) return false;
        if (!previewPost) previewPost.emplace();
        auto& playback = *previewPost;
        effect.Preview(playback.Sample(stages, ImGui::GetIO().DeltaTime));
        if (!open) return false;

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

    bool BackgroundControls(Background2DDesc& bg, const StudioPaths& paths, IScene& scene)
    {
        ImGui::SeparatorText("Background 2D");
        ImGui::PushID("Background2D");
        bool dirty = ImGui::Checkbox("Enabled", &bg.enabled);
        if (ImGui::BeginCombo("Texture", bg.texture.empty() ? "Select image..." : bg.texture.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                const std::initializer_list<std::string_view> images = {".png", ".jpg", ".jpeg", ".bmp"};
                textures = paths.AssetFiles(StudioPaths::Textures, images);
                if (paths.Enabled())
                {
                    const auto local = StudioPaths(paths.Resolve("Assets")).Files(nullptr, images);
                    textures.insert(textures.end(), local.begin(), local.end());
                }
            }
            if (textures.empty()) ImGui::TextDisabled("No images found in Textures or Assets.");
            for (const auto& file : textures)
            {
                if (ImGui::Selectable(file.c_str(), bg.texture == file))
                {
                    bg.texture = file;
                    bg.enabled = true;
                    dirty = true;
                }
                if (bg.texture == file) ImGui::SetItemDefaultFocus();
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
            ImGui::TextColored({1,.5f,.3f,1}, "Select a readable image.");
        if (bg.enabled && scene.GetEnvironment() && scene.GetEnvironment()->Settings().sky != SkyType::None)
            ImGui::TextWrapped("空が背景を覆う場合は Environment の Sky を None にしてください。");
        ImGui::PopID();
        return dirty;
    }

    static bool OceanControls(LayoutDraft::Json& entry, const std::array<float, 3>& deep,
                              OceanComponent* preview)
    {
        bool dirty = false;
        OceanSettings sea;
        auto shallow = entry.value("shallowColor", std::array<float, 3>{
            sea.shallowColor.x, sea.shallowColor.y, sea.shallowColor.z});
        if (ImGui::ColorEdit3("Shallow Color", shallow.data()))
        {
            entry["shallowColor"] = shallow;
            dirty = true;
        }
        auto slider = [&](const char* label, const char* key, float& value,
                          float min, float max, const char* format = "%.2f") {
            value = entry.value(key, value);
            if (ImGui::SliderFloat(label, &value, min, max, format, ImGuiSliderFlags_AlwaysClamp))
            {
                entry[key] = value;
                dirty = true;
            }
        };
        slider("Wave Strength", "waveStrength", sea.waveStrength, 0.f, 1.f);
        slider("Wave Speed", "waveSpeed", sea.waveSpeed, 0.f, 4.f);
        ImGui::SetItemTooltip("0 で波の動きを止めます。");
        slider("Wave Scale", "waveScale", sea.waveScale, .05f, 5.f);
        ImGui::SetItemTooltip("大きくするほど波の間隔が狭くなります。");
        slider("Wind Angle (deg)", "windAngle", sea.windAngle, -180.f, 180.f, "%.0f");
        ImGui::SetItemTooltip("波が進む向き。0° は +X、90° は +Z、−90° は −Z です。");
        slider("Reflection", "reflectionStrength", sea.reflectionStrength, 0.f, 1.f);
        slider("Sun Glitter", "sunGlitterStrength", sea.sunGlitterStrength, 0.f, 4.f);

        auto toggle = [&](const char* label, const char* key, bool& value) {
            value = entry.value(key, value);
            if (ImGui::Checkbox(label, &value))
            {
                entry[key] = value;
                dirty = true;
            }
        };
        auto& shore = sea.shore;
        toggle("Depth Color", "depthColor", shore.depthColor);
        ImGui::BeginDisabled(!shore.depthColor);
        slider("Depth Range", "depthRange", shore.depthRange, .05f, 30.f);
        ImGui::SetItemTooltip("この水深で深い海の色になります。");
        ImGui::EndDisabled();
        toggle("Shore Foam", "foamEnabled", shore.foamEnabled);
        ImGui::BeginDisabled(!shore.foamEnabled);
        slider("Foam Width", "foamWidth", shore.foamWidth, .01f, 5.f);
        ImGui::SetItemTooltip("白波が届く水深。緩い斜面では広がります。");
        slider("Foam Strength", "foamStrength", shore.foamStrength, 0.f, 1.f);
        slider("Foam Speed", "foamSpeed", shore.foamSpeed, 0.f, 4.f);
        auto foam = entry.value("foamColor", std::array<float, 3>{
            shore.foamColor.x, shore.foamColor.y, shore.foamColor.z});
        if (ImGui::ColorEdit3("Foam Color", foam.data()))
        {
            entry["foamColor"] = foam;
            dirty = true;
        }
        shore.foamColor = Vector3(foam[0], foam[1], foam[2]);
        ImGui::EndDisabled();
        if (preview && !preview->HasHeightMap() && (shore.depthColor || shore.foamEnabled))
            ImGui::TextWrapped("白波と水深の色分けには地形モデルが必要です。");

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

    std::vector<std::string> meshes;
    bool MeshPicker(const StudioPaths& paths, const char* label, std::string& model)
    {
        if (!ImGui::BeginCombo(label, model.empty() ? "Select mesh..." : model.c_str()))
        {
            return false;
        }
        if (ImGui::IsWindowAppearing())
        {
            meshes = paths.Meshes(paths.Enabled() ? StudioPaths::Terrain : nullptr);
            if (!paths.Enabled())
            {
                std::stable_partition(meshes.begin(), meshes.end(), [](const auto& path) {
                    return path.starts_with("Terrain/");
                });
            }
        }
        bool changed = false;
        if (meshes.empty())
        {
            ImGui::TextDisabled("No terrain meshes found");
        }
        for (const auto& file : meshes)
        {
            if (ImGui::Selectable(file.c_str(), model == file))
            {
                changed = model != file;
                model = file;
            }
            if (model == file)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
        return changed;
    }
};

} // namespace toy::kit
