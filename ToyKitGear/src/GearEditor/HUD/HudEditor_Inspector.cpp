#include "GearUI/Theme.h"
#include "HudEditor.h"
#include "KitStudio/GearPaths.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

void HudEditor::WidgetInspector(HudSlotDesc& slot)
{
    if (slot.type == HudSlotType::Gauge && ImGui::InputText(Label("Label"), &slot.label))
    {
        Changed();
    }
    bool enabled = slot.widget.has_value();
    if (ImGui::Checkbox(Label("Create widget"), &enabled))
    {
        if (enabled)
        {
            slot.widget.emplace();
        }
        else
        {
            slot.widget.reset();
        }
        Changed();
    }
    ImGui::SetItemTooltip("%s", Tr("When on, the HUD creates the widget. A C++ widget with the same ID takes precedence."));
    if (!enabled)
    {
        return;
    }

    auto& w = *slot.widget;
    float rgb[] = {w.color.x, w.color.y, w.color.z};
    if (ImGui::ColorEdit3(Label("Color"), rgb))
    {
        w.color = Vector3(rgb[0], rgb[1], rgb[2]);
        Changed();
    }
    if (slot.type == HudSlotType::Panel)
    {
        if (ImGui::SliderFloat(Label("Opacity"), &w.alpha, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        {
            Changed();
        }
        return;
    }
    if (ImGui::BeginCombo(Label("Font"), w.font.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            fonts = GearPaths(assetRoot).AssetFiles(GearPaths::Font, {".ttf", ".otf", ".ttc"});
        }
        for (const auto& font : fonts)
        {
            if (ImGui::Selectable(font.c_str(), font == w.font))
            {
                w.font = font;
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::DragInt(Label("Font size"), &w.fontSize, 1, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp))
    {
        Changed();
    }
    if (slot.type != HudSlotType::Text)
    {
        return;
    }
    bool fixed = w.text.has_value();
    if (ImGui::Checkbox(Label("Fixed text"), &fixed))
    {
        if (fixed)
        {
            w.text.emplace();
        }
        else
        {
            w.text.reset();
        }
        Changed();
    }
    if (w.text && ImGui::InputTextMultiline(Label("Text"), &*w.text, {-1, ImGui::GetTextLineHeight() * 3}))
    {
        Changed();
    }
}

void HudEditor::RefreshTextures()
{
    measuredTexture.clear();
    const GearPaths paths(assetRoot);
    textures = paths.Files(GearPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
}

// 画像スロットの表示元と、サイズ変更時に維持する画像の縁を設定する。
void HudEditor::ImageInspector(HudSlotDesc& slot)
{
    if (ImGui::InputInt(Label("Draw Order"), &slot.drawOrder))
    {
        Changed();
    }
    ImGui::SetItemTooltip("%s", Tr("Larger values draw in front. OniTaiji's gauges use 90 to 93."));
    std::string source = Tr("Texture");
    if (!slot.capturePreset.empty())
    {
        source = Tr("Preset / ") + slot.capturePreset;
    }
    if (!slot.captureId.empty())
    {
        source = Tr("Instance / ") + slot.captureId;
    }
    if (ImGui::BeginCombo(Label("Source"), source.c_str()))
    {
        const bool file = slot.captureId.empty() && slot.capturePreset.empty();
        if (ImGui::Selectable(Label("Texture"), file) && !file)
        {
            slot.captureId.clear();
            slot.capturePreset.clear();
            Changed();
        }
        auto choices = [&](const char* title, const auto& ids, std::string& selected, std::string& other) {
            if (ids.empty())
            {
                return;
            }
            ImGui::SeparatorText(title);
            ImGui::PushID(title);
            for (const auto& id : ids)
            {
                if (!ImGui::Selectable(id.c_str(), id == selected))
                {
                    continue;
                }
                // 画像とキャプチャは排他で保存する。参照先を切り替えるときは画像用の分割設定も外す。
                slot.texture.clear();
                slot.nineSlice = {};
                other.clear();
                selected = id;
                Changed();
            }
            ImGui::PopID();
        };
        choices(Label("SceneCapture / Presets"), capturePresets, slot.capturePreset, slot.captureId);
        choices(Label("SceneCapture / Instances"), captureIds, slot.captureId, slot.capturePreset);
        ImGui::EndCombo();
    }
    if (!slot.capturePreset.empty() || !slot.captureId.empty())
    {
        const bool preset = !slot.capturePreset.empty();
        const auto& ids = preset ? capturePresets : captureIds;
        const auto& id = preset ? slot.capturePreset : slot.captureId;
        if (std::find(ids.begin(), ids.end(), id) == ids.end())
        {
            ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Capture not found in scene"));
        }
        return;
    }
    const auto display = [](const std::string& path) {
        static const auto prefix = GearPaths::Prefix(GearPaths::Textures);
        return path.starts_with(prefix) ? path.c_str() + prefix.size() : path.c_str();
    };
    ImGui::TextDisabled("%s", Tr("Texture   /   KitGear/Textures"));
    ImGui::SetNextItemWidth(-100);
    if (ImGui::BeginCombo("##texture", slot.texture.empty() ? Tr("(None)") : display(slot.texture)))
    {
        if (ImGui::Selectable(Label("(None)"), slot.texture.empty()) && !slot.texture.empty())
        {
            slot.texture.clear();
            Changed();
        }
        for (const auto& path : textures)
        {
            const bool active = path == slot.texture;
            if (ImGui::Selectable(display(path), active) && !active)
            {
                slot.texture = path;
                Changed();
            }
            if (active)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Refresh")))
    {
        RefreshTextures();
        previewPending = true;
    }
    if (!slot.texture.empty() && !std::binary_search(textures.begin(), textures.end(), slot.texture))
    {
        ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Texture not found in list"));
    }
    else if (textures.empty())
    {
        ImGui::TextDisabled("%s", Tr("Add PNG, JPG or BMP files and refresh."));
    }
    auto& slice = slot.nineSlice;
    if (ImGui::Checkbox(Label("9-Slice"), &slice.enabled))
    {
        Changed();
    }
    ImGui::SetItemTooltip("%s", Tr("Keeps the corners and stretches edges and center. Borders are pixels from the image edges."));
    if (!slice.enabled)
    {
        return;
    }
    if (measuredTexture != slot.texture)
    {
        measuredTexture = slot.texture;
        sourceWidth = sourceHeight = 0;
        if (!slot.texture.empty())
        {
            if (auto* surface = IMG_Load((GearPaths(assetRoot).Resolve(slot.texture)).string().c_str()))
            {
                sourceWidth = surface->w;
                sourceHeight = surface->h;
                SDL_DestroySurface(surface);
            }
        }
    }
    if (sourceWidth)
    {
        ImGui::TextDisabled(Tr("Source  %d x %d px"), sourceWidth, sourceHeight);
    }
    auto edges = [&](const char* label, int& a, int& b) {
        int values[] = {a,b};
        if (ImGui::DragInt2(label, values, 1.f, 0, 16384, "%d", ImGuiSliderFlags_AlwaysClamp))
        {
            a = values[0];
            b = values[1];
            Changed();
        }
    };
    edges(Label("Border L/T"), slice.left, slice.top);
    edges(Label("Border R/B"), slice.right, slice.bottom);
    if (ImGui::DragFloat(Label("Corner Scale"), &slice.cornerScale, .01f, .01f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
    {
        Changed();
    }
    if (sourceWidth && !slice.Fits(sourceWidth, sourceHeight))
    {
        ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Adjust borders so at least 1px of center remains. Currently drawn normally."));
    }
}

} // namespace toy::kit::gear
