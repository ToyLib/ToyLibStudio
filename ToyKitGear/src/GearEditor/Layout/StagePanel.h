#include "KitWorld/Capture/SceneCaptureJson.h"
#pragma once

#include "GearUI/Theme.h"
#include "Environment/OceanComponent.h"
#include "KitScene/IScene.h"
#include "LayoutDraft.h"
#include "DifficultyPanel.h"
#include "LayoutRotation.h"
#include "GroundPanel.h"
#include "StageEffects.h"
#include "KitCore/Project/DefinitionPaths.h"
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
        bool dirty = mEffects.BackgroundControls(draft.desc.background2D, paths, scene);
        mDifficulty.Draw(paths);
        dirty |= EditSettings(draft.desc, paths);
        dirty |= EditStaging(draft.desc);
        dirty |= mEffects.EditPostEffect(draft.desc.postEffect, scene.GetPostEffect());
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
        dirty |= mGrounds.Draw(draft, paths, scene, assets);
        return dirty;
    }

    void Restore(IScene& scene, const SceneLayoutDesc& layout)
    {
        mEffects.Restore(scene, layout);
        mGrounds.Restore(scene, layout);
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

    GroundPanel mGrounds;
    StageEffects mEffects;
};

} // namespace toy::kit::gear
