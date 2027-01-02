#pragma once

#include "GearUI/ChoiceText.h"
#include "KitScene/IScene.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Theme.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include <imgui.h>

namespace toy::kit::gear
{
class StageEffects
{
public:
    void Restore(IScene& scene, const SceneLayoutDesc& layout)
    {
        if (mPreviewPost)
        {
            scene.GetPostEffect().Preview(std::nullopt);
            mPreviewPost.reset();
        }
        if (mPreviewBackground && *mPreviewBackground != layout.background2D)
        {
            scene.GetStage().ApplyBackground(layout.background2D);
        }
        mPreviewBackground.reset();
    }

    // 選択した画面効果の種類に応じて、パラメーターと再生方法を編集する。
    bool EditPostEffect(ScenePostEffectSettings& stages, ScenePostEffect& effect)
    {
        const bool open = ImGui::CollapsingHeader(Label("Post Effect"));
        if (!open && !mPreviewPost)
        {
            return false;
        }
        if (!mPreviewPost)
        {
            mPreviewPost.emplace();
        }
        auto& playback = *mPreviewPost;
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
            bool changed = ImGui::Combo(Label("Type"), &type, toy::kit::gear::ChoiceText(PostEffectNames).data(), IM_ARRAYSIZE(PostEffectNames));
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
                mTextures = paths.AssetFiles(DefinitionPaths::Textures, images);
                if (paths.Enabled())
                {
                    const auto local = paths.Files(nullptr, images);
                    mTextures.insert(mTextures.end(), local.begin(), local.end());
                }
            }
            if (mTextures.empty())
            {
                ImGui::TextDisabled("%s", Tr("No images found in Textures or Assets."));
            }
            for (const auto& file : mTextures)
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
        if (ImGui::Combo(Label("Fit##image"), &fit, toy::kit::gear::ChoiceText(BackgroundFitNames).data(), IM_ARRAYSIZE(BackgroundFitNames)))
        {
            bg.fit = static_cast<BackgroundFit>(fit);
            dirty = true;
        }
        ImGui::SetItemTooltip("%s", Tr("Cover fills the screen, Contain shows the whole image, Stretch scales each axis separately."));
        if (!mPreviewBackground || *mPreviewBackground != bg || dirty)
        {
            mImageLoaded = scene.GetStage().ApplyBackground(bg);
            mPreviewBackground = bg;
        }
        if (!mImageLoaded)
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

private:
    std::optional<PostEffectPlayback> mPreviewPost;
    std::vector<std::string> mTextures;
    std::optional<Background2DDesc> mPreviewBackground;
    bool mImageLoaded{true};
};
}
