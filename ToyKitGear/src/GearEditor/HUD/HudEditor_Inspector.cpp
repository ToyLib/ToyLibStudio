#include "HudEditor.h"
#include "KitStudio/StudioPaths.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>

namespace toy::kit::gear {

void HudEditor::WidgetInspector(HudSlotDesc& slot)
{
    if (slot.type == HudSlotType::Gauge && ImGui::InputText("Label", &slot.label))
    {
        Changed();
    }
    bool enabled = slot.widget.has_value();
    if (ImGui::Checkbox("Create widget", &enabled))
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
    ImGui::SetItemTooltip("有効にすると HUD から部品を生成します。同じ ID の C++ 部品があればそちらを優先します。");
    if (!enabled)
    {
        return;
    }

    auto& w = *slot.widget;
    float rgb[] = {w.color.x, w.color.y, w.color.z};
    if (ImGui::ColorEdit3("Color", rgb))
    {
        w.color = Vector3(rgb[0], rgb[1], rgb[2]);
        Changed();
    }
    if (slot.type == HudSlotType::Panel)
    {
        if (ImGui::SliderFloat("Opacity", &w.alpha, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        {
            Changed();
        }
        return;
    }
    if (ImGui::BeginCombo("Font", w.font.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            fonts = StudioPaths(assetRoot).AssetFiles(StudioPaths::Font, {".ttf", ".otf", ".ttc"});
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
    if (ImGui::DragInt("Font size", &w.fontSize, 1, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp))
    {
        Changed();
    }
    if (slot.type != HudSlotType::Text)
    {
        return;
    }
    bool fixed = w.text.has_value();
    if (ImGui::Checkbox("Fixed text", &fixed))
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
    if (w.text && ImGui::InputTextMultiline("Text", &*w.text, {-1, ImGui::GetTextLineHeight() * 3}))
    {
        Changed();
    }
}

void HudEditor::RefreshTextures()
{
    measuredTexture.clear();
    const StudioPaths paths(assetRoot);
    textures = paths.Files(StudioPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
}

// 画像スロットの表示元と、サイズ変更時に維持する画像の縁を設定する。
void HudEditor::ImageInspector(HudSlotDesc& slot)
{
    if (ImGui::InputInt("Draw Order", &slot.drawOrder))
    {
        Changed();
    }
    ImGui::SetItemTooltip("大きい値ほど手前に表示します。鬼退治のゲージは 90 ～ 93 です。");
    std::string source = "Texture";
    if (!slot.capturePreset.empty())
    {
        source = "Preset / " + slot.capturePreset;
    }
    if (!slot.captureId.empty())
    {
        source = "Instance / " + slot.captureId;
    }
    if (ImGui::BeginCombo("Source", source.c_str()))
    {
        const bool file = slot.captureId.empty() && slot.capturePreset.empty();
        if (ImGui::Selectable("Texture", file) && !file)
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
        choices("SceneCapture / Presets", capturePresets, slot.capturePreset, slot.captureId);
        choices("SceneCapture / Instances", captureIds, slot.captureId, slot.capturePreset);
        ImGui::EndCombo();
    }
    if (!slot.capturePreset.empty() || !slot.captureId.empty())
    {
        const bool preset = !slot.capturePreset.empty();
        const auto& ids = preset ? capturePresets : captureIds;
        const auto& id = preset ? slot.capturePreset : slot.captureId;
        if (std::find(ids.begin(), ids.end(), id) == ids.end())
        {
            ImGui::TextColored({1,.55f,.4f,1}, "Capture not found in scene");
        }
        return;
    }
    const auto display = [](const std::string& path) {
        static const auto prefix = StudioPaths::Prefix(StudioPaths::Textures);
        return path.starts_with(prefix) ? path.c_str() + prefix.size() : path.c_str();
    };
    ImGui::TextDisabled("Texture   /   Studio/Textures");
    ImGui::SetNextItemWidth(-100);
    if (ImGui::BeginCombo("##texture", slot.texture.empty() ? "(None)" : display(slot.texture)))
    {
        if (ImGui::Selectable("(None)", slot.texture.empty()) && !slot.texture.empty())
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
    if (ImGui::Button("Refresh"))
    {
        RefreshTextures();
        previewPending = true;
    }
    if (!slot.texture.empty() && !std::binary_search(textures.begin(), textures.end(), slot.texture))
    {
        ImGui::TextColored({1,.55f,.4f,1}, "Texture not found in list");
    }
    else if (textures.empty())
    {
        ImGui::TextDisabled("Add PNG, JPG or BMP files and refresh.");
    }
    auto& slice = slot.nineSlice;
    if (ImGui::Checkbox("9-Slice", &slice.enabled))
    {
        Changed();
    }
    ImGui::SetItemTooltip("四隅を保ち、辺と中央を引き伸ばします。境界は元画像の端からのピクセル数です。");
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
            if (auto* surface = IMG_Load((StudioPaths(assetRoot).Resolve(slot.texture)).string().c_str()))
            {
                sourceWidth = surface->w;
                sourceHeight = surface->h;
                SDL_DestroySurface(surface);
            }
        }
    }
    if (sourceWidth)
    {
        ImGui::TextDisabled("Source  %d x %d px", sourceWidth, sourceHeight);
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
    edges("Border L/T", slice.left, slice.top);
    edges("Border R/B", slice.right, slice.bottom);
    if (ImGui::DragFloat("Corner Scale", &slice.cornerScale, .01f, .01f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
    {
        Changed();
    }
    if (sourceWidth && !slice.Fits(sourceWidth, sourceHeight))
    {
        ImGui::TextColored({1,.65f,.3f,1}, "中央が 1px 以上残るように境界を調整してください。現在は通常表示です。");
    }
}

} // namespace toy::kit::gear
