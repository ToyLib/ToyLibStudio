#include "GearUI/Theme.h"
#include "HudEditor.h"
#include "KitUI/Menu/MenuJson.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

void HudEditor::FontInspector(std::string& path, int& size)
{
    if (ImGui::BeginCombo(Label("Font"), path.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            fonts = document.Paths().AssetFiles(DefinitionPaths::Font, {".ttf", ".otf", ".ttc"});
        }
        for (const auto& font : fonts)
        {
            if (ImGui::Selectable(font.c_str(), font == path))
            {
                path = font;
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::DragInt(Label("Font size"), &size, 1, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp))
    {
        Changed();
    }
}

void HudEditor::LockOnInspector()
{
    auto& markers = hud.lockOnMarkers;
    ImGui::Checkbox(Label("Enabled"), &markers.enabled);
    ImGui::TextWrapped("%s", Tr("Candidate and Locked are the images shown at the feet of a lock-on candidate and a locked target."));
    auto pick = [&](const char* label, std::string& image)
    {
        if (ImGui::BeginCombo(label, image.empty() ? Tr("(None)") : image.c_str()))
        {
            if (ImGui::Selectable(Label("(None)"), image.empty()))
            {
                image.clear();
            }
            for (const auto& path : textures)
            {
                if (ImGui::Selectable(path.c_str(), path == image))
                {
                    image = path;
                }
            }
            ImGui::EndCombo();
        }
    };
    pick(Label("Candidate"), markers.candidate);
    pick(Label("Locked"), markers.locked);
    ImGui::DragFloat(Label("Width"), &markers.size.x, .05f, .01f, 1000.f);
    ImGui::DragFloat(Label("Depth"), &markers.size.y, .05f, .01f, 1000.f);
    ImGui::DragFloat(Label("Ground lift"), &markers.groundLift, .01f);
    ImGui::Checkbox(Label("Fit to Ground Plane"), &markers.fitToGroundPlane);
    ImGui::SetItemTooltip("%s", Tr("Places the foot mark on a Plane or Ocean surface above the ground."));
    bool limited = markers.characters.has_value();
    if (ImGui::Checkbox(Label("Only listed characters"), &limited))
    {
        if (limited)
        {
            markers.characters.emplace();
        }
        else
        {
            markers.characters.reset();
        }
    }
    if (!limited)
    {
        return;
    }
    auto& ids = *markers.characters;
    if (ImGui::BeginCombo("##character", mMarkerCharacter.c_str()))
    {
        for (const auto& id : mBoardCharacters)
        {
            if (ImGui::Selectable(id.c_str(), id == mMarkerCharacter))
            {
                mMarkerCharacter = id;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::InputText(Label("Character ID"), &mMarkerCharacter);
    ImGui::BeginDisabled(!DefinitionPaths::ValidId(mMarkerCharacter) || ids.contains(mMarkerCharacter));
    if (ImGui::Button(Label("Add")))
    {
        ids.insert(mMarkerCharacter);
        mMarkerCharacter.clear();
    }
    ImGui::EndDisabled();
    for (auto it = ids.begin(); it != ids.end();)
    {
        ImGui::PushID(it->c_str());
        ImGui::TextUnformatted(it->c_str());
        ImGui::SameLine();
        const bool remove = ImGui::SmallButton(Label("Remove"));
        ImGui::PopID();
        it = remove ? ids.erase(it) : std::next(it);
    }
}

void HudEditor::NameBoardInspector()
{
    auto& boards = hud.nameBoards;
    auto choose = [&](const char* label, std::string& selectedId, bool allowHidden)
    {
        const char* preview = selectedId.empty() ? Tr("Hidden") : selectedId.c_str();
        if (ImGui::BeginCombo(label, preview))
        {
            if (allowHidden && ImGui::Selectable(Label("Hidden"), selectedId.empty()))
            {
                selectedId.clear();
            }
            for (const auto& [id, style] : boards.styles)
            {
                if (ImGui::Selectable(id.c_str(), selectedId == id))
                {
                    selectedId = id;
                }
            }
            ImGui::EndCombo();
        }
    };
    auto distance = [](NameBoardDistance& value)
    {
        ImGui::DragFloat(Label("Max Distance"), &value.maxDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(Label("Fade Distance"), &value.fadeDistance, .1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
    };
    ImGui::TextDisabled("%s", Tr("Scenes using this HUD"));
    for (const auto& id : mBoardScenes)
    {
        ImGui::BulletText("%s", id.c_str());
    }
    ImGui::Checkbox(Label("Enabled"), &boards.enabled);
    distance(boards.distance);
    bool local = boards.scenes.contains(scene);
    if (ImGui::Checkbox(Label("Override distance for this scene"), &local))
    {
        if (local)
        {
            boards.scenes[scene] = boards.distance;
        }
        else
        {
            boards.scenes.erase(scene);
        }
    }
    if (local)
    {
        ImGui::PushID("local");
        distance(boards.scenes.at(scene));
        ImGui::PopID();
    }
    ImGui::SeparatorText(Tr("Name board style"));
    if (!boards.styles.contains(mBoardStyle))
    {
        mBoardStyle = boards.styles.empty() ? "" : boards.styles.begin()->first;
    }
    choose("##style", mBoardStyle, false);
    ImGui::InputText(Label("New ID"), &mBoardId);
    ImGui::BeginDisabled(!DefinitionPaths::ValidId(mBoardId) || boards.styles.contains(mBoardId));
    if (ImGui::Button(Label("Add")))
    {
        boards.styles.emplace(mBoardId, NameBoardStyle{});
        mBoardStyle = mBoardId;
        mBoardId.clear();
        if (boards.styles.size() == 1)
        {
            boards.defaultStyle = mBoardStyle;
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(mBoardStyle.empty());
    if (ImGui::Button(Label("Rename")))
    {
        boards.Rename(mBoardStyle, mBoardId);
        mBoardStyle = mBoardId;
        mBoardId.clear();
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Label("Remove")) && !mBoardStyle.empty())
    {
        if (!boards.Remove(mBoardStyle))
        {
            status = Tr("Remove style assignments first.");
            failed = true;
        }
        else
        {
            mBoardStyle.clear();
        }
    }
    if (auto it = boards.styles.find(mBoardStyle); it != boards.styles.end())
    {
        auto& style = it->second;
        FontInspector(style.font, style.fontSize);
        ImGui::ColorEdit3(Label("Color"), &style.color.x);
        ImGui::Checkbox(Label("Black outline"), &style.outline);
        ImGui::Checkbox(Label("Show HP"), &style.showHp);
    }
    ImGui::SeparatorText(Tr("Characters"));
    choose(Label("Default"), boards.defaultStyle, true);
    if (ImGui::BeginCombo("##character", mBoardCharacter.c_str()))
    {
        for (const auto& id : mBoardCharacters)
        {
            if (ImGui::Selectable(id.c_str(), id == mBoardCharacter))
            {
                mBoardCharacter = id;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::InputText(Label("Character ID"), &mBoardCharacter);
    ImGui::BeginDisabled(!DefinitionPaths::ValidId(mBoardCharacter) || boards.characters.contains(mBoardCharacter));
    if (ImGui::Button(Label("Assign style")))
    {
        boards.characters.emplace(mBoardCharacter, mBoardStyle);
    }
    ImGui::EndDisabled();
    for (auto it = boards.characters.begin(); it != boards.characters.end();)
    {
        auto& [id, style] = *it;
        ImGui::PushID(id.c_str());
        ImGui::TextUnformatted(id.c_str());
        choose("##assignment", style, true);
        ImGui::SameLine();
        const bool remove = ImGui::SmallButton(Label("Remove"));
        ImGui::PopID();
        if (remove)
        {
            it = boards.characters.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void HudEditor::MenuReference(std::string& id, bool optional)
{
    if (ImGui::BeginCombo(Label("Menu ID"), id.c_str()))
    {
        if (optional && ImGui::Selectable(Label("None"), id.empty()))
        {
            id.clear();
            Changed();
        }
        for (const auto& name : MenuIds(document.Paths()))
        {
            if (ImGui::Selectable(name.c_str(), id == name))
            {
                id = name;
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    if (!id.empty() && ImGui::Button(Label("Edit in Menu Designer")))
    {
        editMenu = id;
    }
}

void HudEditor::MenuInspector(HudSlotDesc& slot)
{
    bool enabled = slot.menu.has_value();
    if (ImGui::Checkbox(Label("Open menu on input"), &enabled))
    {
        if (enabled)
        {
            slot.menu = HudMenu{{Button::Confirm, Button::Start}, {}};
        }
        else
        {
            slot.menu.reset();
        }
        Changed();
    }
    if (!slot.menu)
    {
        return;
    }
    auto& buttons = slot.menu->buttons;
    std::string names;
    for (auto b : buttons)
    {
        names += (names.empty() ? std::string{} : " / ") + InputName(b);
    }
    if (ImGui::BeginCombo(Label("Open buttons"), names.c_str()))
    {
        for (int n = 0; n < int(Button::Count); ++n)
        {
            const auto button = Button(n);
            const auto it = std::ranges::find(buttons, button);
            if (ImGui::Selectable(InputName(button), it != buttons.end(), ImGuiSelectableFlags_NoAutoClosePopups))
            {
                if (it == buttons.end())
                {
                    buttons.push_back(button);
                }
                else
                {
                    buttons.erase(it);
                }
                Changed();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextWrapped("%s", Tr("Menu height follows the number of items."));
    MenuReference(slot.menu->id, false);
}

void HudEditor::WidgetInspector(HudSlotDesc& slot)
{
    if (slot.type == HudSlotType::Gauge && ImGui::InputText(Label("Label"), &slot.label))
    {
        Changed();
    }
    const bool standard = StandardHud::Find(slot.id) != nullptr;
    bool enabled = slot.widget.has_value();
    ImGui::BeginDisabled(standard);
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
    ImGui::EndDisabled();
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
    FontInspector(w.font, w.fontSize);
    if (slot.type == HudSlotType::Gauge)
    {
        using Kind = HudGaugeSource::Kind;
        auto name = [](const std::optional<HudGaugeSource>& src) -> std::string {
            if (!src)
            {
                return Tr("Manual (C++)");
            }
            if (src->kind == Kind::PlayerHP)
            {
                return Tr("Player HP");
            }
            return std::string(Tr(src->kind == Kind::PlayerResource ? "Player resource" : "Player cooldown"))
                   + " / " + src->resource;
        };
        if (ImGui::BeginCombo(Label("Data source"), name(w.source).c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                resources = PlayerResources();
            }
            auto option = [&](std::optional<HudGaugeSource> src) {
                if (ImGui::Selectable(name(src).c_str(), src == w.source))
                {
                    w.source = std::move(src);
                    Changed();
                }
            };
            option(std::nullopt);
            option(HudGaugeSource{});
            for (const auto& id : resources)
            {
                option(HudGaugeSource{Kind::PlayerResource, id});
                option(HudGaugeSource{Kind::PlayerCooldown, id});
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", Tr("Gauges hide when the player or source is unavailable."));
        bool alternate = w.gauge.has_value();
        if (ImGui::Checkbox(Label("Alternate gauge color"), &alternate))
        {
            if (alternate)
            {
                w.gauge.emplace();
            }
            else
            {
                w.gauge.reset();
            }
            Changed();
        }
        if (!alternate)
        {
            return;
        }
        auto& g = *w.gauge;
        if (ImGui::ColorEdit3(Label("Alternate color"), &g.alternateColor.x))
        {
            Changed();
        }
        if (ImGui::Checkbox(Label("Show readiness"), &g.progress))
        {
            Changed();
        }
        if (g.progress)
        {
            if (ImGui::InputText(Label("Waiting text"), &g.waiting))
            {
                Changed();
            }
            if (ImGui::InputText(Label("Ready text"), &g.ready))
            {
                Changed();
            }
        }
        else if (ImGui::SliderFloat(Label("Warn at or below"), &g.threshold, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        {
            Changed();
        }
        return;
    }
    auto& shadow = w.shadow;
    if (ImGui::Checkbox(Label("Text shadow"), &shadow.enabled))
    {
        Changed();
    }
    if (shadow.enabled)
    {
        if (ImGui::SliderFloat(Label("Shadow alpha"), &shadow.opacity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        {
            Changed();
        }
        float offset[] = {shadow.offset.x, shadow.offset.y};
        if (ImGui::DragFloat2(Label("Shadow Offset X/Y"), offset, 0.1f,
                              HudTextShadow::kMinOffset, HudTextShadow::kMaxOffset, "%.1f", ImGuiSliderFlags_AlwaysClamp))
        {
            shadow.offset.Set(offset[0], offset[1]);
            Changed();
        }
    }
    if (standard)
    {
        return;
    }
    bool clock = w.clockFormat.has_value();
    if (ImGui::Checkbox(Label("Game clock"), &clock))
    {
        if (clock)
        {
            w.text.reset();
            w.clockFormat = "{HH}:{mm}";
        }
        else
        {
            w.clockFormat.reset();
        }
        Changed();
    }
    if (clock)
    {
        if (ImGui::InputText(Label("Clock format"), &*w.clockFormat))
        {
            Changed();
        }
        ImGui::TextDisabled("%s", Tr("{HH} hours, {mm} minutes"));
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
    const auto& paths = document.Paths();
    textures = paths.Files(DefinitionPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
}

// 画像スロットの表示元と、サイズ変更時に維持する画像の縁を設定する。
void HudEditor::ImageInspector(HudSlotDesc& slot)
{
    if (ImGui::InputInt(Label("Draw Order"), &slot.drawOrder))
    {
        Changed();
    }
    ImGui::SetItemTooltip("%s", Tr("Larger values draw in front of lower layers."));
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
        static const auto prefix = DefinitionPaths::Prefix(DefinitionPaths::Textures);
        return path.starts_with(prefix) ? path.c_str() + prefix.size() : path.c_str();
    };
    ImGui::TextDisabled(Tr("Texture   /   %s"), DefinitionPaths::Prefix(DefinitionPaths::Textures).c_str());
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
            if (auto* surface = IMG_Load((document.Paths().Resolve(slot.texture)).string().c_str()))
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
