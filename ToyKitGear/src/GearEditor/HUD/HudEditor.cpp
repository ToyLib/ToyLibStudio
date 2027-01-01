#include "Utils/Log.h"
#include "KitUI/HUD/StandardHud.h"
#include "GearUI/Theme.h"
#include "HudEditor.h"
#include "KitScene/IScene.h"
#include "../Common/SceneFileBar.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Engine/Core/Application.h"
#include "GearUI/EditorUI.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

namespace {
constexpr const char* kinds[] = {"Panel", "Gauge", "Text", "MessageBox", "Image"};
constexpr const char* anchors[] = {"TopLeft","Top","TopRight","Left","Center","Right",
                                   "BottomLeft","Bottom","BottomRight"};

struct ParentChange
{
    std::string id, parent;
};

void DropTarget(const std::string& parent, ParentChange& change)
{
    if (!ImGui::BeginDragDropTarget())
    {
        return;
    }
    if (const auto* payload = ImGui::AcceptDragDropPayload("HUD_SLOT"))
    {
        change = {static_cast<const char*>(payload->Data), parent};
    }
    ImGui::EndDragDropTarget();
}

void List(std::vector<HudSlotDesc>& slots, std::string& selected, ParentChange& change)
{
    for (auto& slot : slots)
    {
        ImGui::PushID(slot.id.c_str());
        std::string title = slot.id;
        if (slot.menu)
        {
            title += Tr(" (menu)");
        }
        if (slot.type == HudSlotType::Image)
        {
            title += Tr("   [Image ") + std::to_string(slot.drawOrder) + "]";
        }
        if (ImGui::Selectable(title.c_str(), selected == slot.id))
        {
            selected = slot.id;
        }
        if (ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload("HUD_SLOT", slot.id.c_str(), slot.id.size()+1);
            ImGui::TextUnformatted(slot.id.c_str());
            ImGui::EndDragDropSource();
        }
        if (slot.CanParent())
        {
            DropTarget(slot.id, change);
        }
        if (!slot.children.empty())
        {
            ImGui::Indent();
            List(slot.children, selected, change);
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
}

struct Location
{
    std::vector<HudSlotDesc>* siblings{};
    size_t index{};
    std::string_view parent;

    HudSlotDesc* Slot() const { return siblings ? &siblings->at(index) : nullptr; }
};

Location Locate(std::vector<HudSlotDesc>& slots, const std::string& id, std::string_view parent = {})
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].id == id)
        {
            return {&slots, i, parent};
        }
        auto child = Locate(slots[i].children, id, slots[i].id);
        if (child.siblings)
        {
            return child;
        }
    }
    return {};
}

HudSlotDesc* Find(std::vector<HudSlotDesc>& slots, const std::string& id)
{
    return Locate(slots, id).Slot();
}

void ParentOptions(const std::vector<HudSlotDesc>& slots, const std::string& selected,
                   std::string_view current, ParentChange& change)
{
    for (const auto& slot : slots)
    {
        if (slot.id == selected || !slot.CanParent())
        {
            continue;
        }
        if (ImGui::Selectable(slot.id.c_str(), current == slot.id))
        {
            change = {selected, slot.id};
        }
        ParentOptions(slot.children, selected, current, change);
    }
}

struct Box
{
    HudSlotDesc* slot;
    UIRect parent, rect;
};

void Collect(std::vector<Box>& boxes, std::vector<HudSlotDesc>& slots, const UIRect& parent)
{
    for (auto& slot : slots)
    {
        const auto rect = slot.layout.Resolve(parent);
        boxes.push_back({&slot, parent, rect});
        Collect(boxes, slot.children, rect);
    }
}

Vector2 Handle(const UIRect& rect, int x, int y)
{
    return Vector2(rect.Left() + (x+1)*.5f*rect.size.x, rect.Top() + (y+1)*.5f*rect.size.y);
}
// 移動・リサイズ・親変更で共通の逆変換。アンカーとピボットを保ったまま左上を合わせる。
void PlaceRect(UILayout& layout, const UIRect& parent, const UIRect& target, bool adjustX, bool adjustY)
{
    if (adjustX)
    {
        if (layout.stretch == UIStretch::Horizontal || layout.stretch == UIStretch::Both)
        {
            layout.stretchMargin.x = (parent.size.x - target.size.x) * .5f;
        }
        else
        {
            layout.size.x = target.size.x;
        }
    }
    if (adjustY)
    {
        if (layout.stretch == UIStretch::Vertical || layout.stretch == UIStretch::Both)
        {
            layout.stretchMargin.y = (parent.size.y - target.size.y) * .5f;
        }
        else
        {
            layout.size.y = target.size.y;
        }
    }
    layout.offset = Vector2::Zero;
    layout.offset = target.pos - layout.Resolve(parent).pos;
}
} // namespace

UIRect HudDrag::Bounds(Vector2 cursor) const
{
    const auto delta = cursor - mouse;
    UIRect result = initial;
    if (!horizontal && !vertical)
    {
        result.pos = initial.pos + delta;
        return result;
    }
    if (horizontal)
    {
        result.size.x = std::max(1.f, initial.size.x + horizontal * delta.x);
        if (horizontal < 0)
        {
            result.pos.x = initial.Right() - result.size.x;
        }
    }
    if (vertical)
    {
        result.size.y = std::max(1.f, initial.size.y + vertical * delta.y);
        if (vertical < 0)
        {
            result.pos.y = initial.Bottom() - result.size.y;
        }
    }
    return result;
}

void HudDrag::Apply(UILayout& layout, Vector2 cursor) const
{
    PlaceRect(layout, parent, Bounds(cursor), horizontal != 0, vertical != 0);
}

void HudEditor::Changed()
{
    previewPending = true;
    failed = false;
    status.clear();
}

void HudEditor::EndPreview(IScene& owner, const UIRect& root) const
{
    auto& bindings = owner.Hud();
    bindings.SetImagePreview(false);
    bindings.SetMessagePreview({}, {});
    // ディスク上のファイルが壊れていても、未保存の配置で再生を続けない。
    if (!owner.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && ready)
    {
        try
        {
            bindings.SetLayout(document.Baseline(), root);
        }
        catch (const std::exception& error)
        {
            // 元のフォントも失われている場合は、適用できた最後の表示を保つ。
            toy::LogWarn("[HUD] Cannot restore preview: %s", error.what());
        }
    }
}

void HudEditor::Preview(HudBindings& bindings, const UIRect& root)
{
    if (!ready)
    {
        return;
    }
    if (previewPending || hud != bindings.Layout())
    {
        try
        {
            hud.Validate();
            bindings.SetLayout(hud, root);
        }
        catch (const std::exception& e)
        {
            failed = true;
            status = e.what();
            bindings.Resize(root);
            return;
        }
        previewPending = false;
    }
    else
    {
        bindings.Resize(root);
    }
    bindings.SetImagePreview(true);
    const auto* slot = Find(hud.slots, selected);
    if (showSample && slot && slot->type == HudSlotType::MessageBox)
    {
        bindings.SetMessagePreview(selected, sampleText);
    }
    else
    {
        bindings.SetMessagePreview({}, {});
    }
    samplePages = bindings.preview.pages;
}

bool HudEditor::Reparent(std::string id, std::string parentID, const UIRect& screen)
{
    auto source = Locate(hud.slots, id);
    if (!source.siblings)
    {
        return false;
    }
    if (source.parent == parentID)
    {
        return true;
    }
    auto& slot = source.siblings->at(source.index);
    if (!parentID.empty())
    {
        auto* parent = Find(hud.slots, parentID);
        if (slot.menu || !parent || !parent->CanParent() || parent == &slot || Find(slot.children, parentID))
        {
            failed = true;
            status = Tr("Choose a parent outside the selected subtree.");
            return false;
        }
    }

    const auto rects = hud.Resolve(screen);
    const auto& target = rects.at(id);
    const auto& parentRect = parentID.empty() ? screen : rects.at(parentID);
    PlaceRect(slot.layout, parentRect, target, true, true);

    HudSlotDesc moved = std::move(slot);
    source.siblings->erase(source.siblings->begin() + source.index);
    // erase で移動先のアドレスも変わり得るので ID で引き直す。
    auto& destination = parentID.empty() ? hud.slots : Find(hud.slots, parentID)->children;
    destination.push_back(std::move(moved));
    selected = id;
    CancelDrag();
    Changed();
    return true;
}

bool HudEditor::DeleteSelected()
{
    if (!ready || selected.empty())
    {
        return false;
    }
    const auto location = Locate(hud.slots, selected);
    if (!location.siblings)
    {
        return false;
    }
    selected = location.parent;
    location.siblings->erase(location.siblings->begin() + location.index);
    CancelDrag();
    Changed();
    return true;
}

bool HudEditor::AddStandardSlot(const std::string& id)
{
    const auto* slot = StandardHud::Find(id);
    if (!slot || hud.Find(id))
    {
        return false;
    }
    hud.slots.push_back(*slot);
    selected = slot->id;
    Changed();
    return true;
}

void HudEditor::AddSlot()
{
    if (StandardHud::Find(newId))
    {
        status = Tr("Reserved ID. Use Add standard HUD.");
        failed = true;
        return;
    }
    if (!DefinitionPaths::ValidId(newId) || Find(hud.slots, newId))
    {
        status = Tr("Use a unique ID starting with a letter (A-Z, a-z, 0-9, _).");
        failed = true;
        return;
    }
    HudSlotDesc slot;
    slot.id = newId;
    slot.type = static_cast<HudSlotType>(newType);
    slot.layout.anchor = UIAnchor::Center;
    slot.layout.size = Vector2(240, newType == 0 || newType == 3 ? 120 : 32);
    if (slot.type == HudSlotType::Image)
    {
        RefreshTextures();
        slot.layout.size = Vector2(128,128);
    }
    auto* parent = Find(hud.slots, selected);
    if (parent && parent->CanParent())
    {
        parent->children.push_back(slot);
    }
    else
    {
        hud.slots.push_back(slot);
    }
    selected = newId;
    newId.clear();
    Changed();
}

// HUD の階層と選択中のスロットをパネルで編集する。配置の基準にはプレビュー対象の画面領域を使う。
void HudEditor::DrawPanel(const UIRect& screen)
{
    const auto action = SceneFileBar{Dirty(), ready && Dirty(), !scene.empty(), false}.Draw();
    if (action == SceneFileBar::Action::Save)
    {
        try
        {
            Save();
        }
        catch (const std::exception& e)
        {
            failed = true;
            status = Tr(e.what());
        }
    }
    if (editor::FileButton(Label("Revert")))
    {
        Revert();
    }
    if (action == SceneFileBar::Action::Reload)
    {
        Reload();
        if (ready && !failed && status.empty())
        {
            status = Tr("Reloaded");
        }
    }
    if (action == SceneFileBar::Action::Revert)
    {
        Revert();
        status = Tr("Restored last saved settings");
    }
    const bool shared = ready && document.Id() != scene;
    const auto& file = document.File();
    const auto target = file.empty() ? std::string{} : file.lexically_relative(document.Paths().GameRoot()).generic_string();
    SceneFileBar::Status(target, Dirty(), shared && status.empty() ?
        Tr("Shared. Saving also updates the source HUD.") : status, failed);
    ImGui::BeginChild("HudTab");
    DrawContents(screen, shared);
    ImGui::EndChild();
}

void HudEditor::DrawContents(const UIRect& screen, bool shared)
{
    if (!scene.empty())
    {
        ImGui::BeginDisabled(Dirty());
        ImGui::SetNextItemWidth(-(ImGui::CalcTextSize(Tr("Assign HUD")).x + ImGui::GetStyle().FramePadding.x * 2 +
                                  ImGui::GetStyle().ItemSpacing.x));
        const auto local = scene + Tr(" (Scene Default)");
        if (ImGui::BeginCombo("##sceneHUD", candidate == scene ? local.c_str() : candidate.c_str()))
        {
            if (ImGui::Selectable(local.c_str(), candidate == scene))
            {
                candidate = scene;
            }
            for (const auto& id : AvailableHuds())
            {
                if (ImGui::Selectable(id.c_str(), candidate == id))
                {
                    candidate = id;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(candidate.empty() || candidate == document.Id());
        if (ImGui::Button(Label("Assign HUD")))
        {
            try
            {
                Assign(candidate);
            }
            catch (const std::exception& ex)
            {
                failed = true;
                status = ex.what();
            }
        }
        ImGui::SetItemTooltip("%s", Tr("Assigns the selected HUD to the current scene and saves."));
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        if (Dirty())
        {
            ImGui::TextDisabled("%s", Tr("Save or reload before switching HUD."));
        }
        if (shared && !status.empty())
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Shared. Saving also updates the source HUD."));
        }
    }
    ImGui::Checkbox(Label("IDs"), &showNames);
    ImGui::SameLine();
    if (ImGui::Checkbox(Label("Guides"), &showGuides))
    {
        CancelDrag();
    }
    if (!ready)
    {
        return;
    }
    if (ImGui::CollapsingHeader(Label("Lock-on")))
    {
        ImGui::PushID("lockOnMarkers");
        LockOnInspector();
        ImGui::PopID();
    }
    if (ImGui::CollapsingHeader(Label("Name board")))
    {
        ImGui::PushID("nameBoards");
        NameBoardInspector();
        ImGui::PopID();
    }
    if (ImGui::CollapsingHeader(Label("Pause menu items")))
    {
        ImGui::PushID("pause");
        MenuReference(hud.pauseMenu, true);
        ImGui::PopID();
    }
    ImGui::TextDisabled("%s", Tr("Drag a box to move. Drag its handles to resize."));
    ImGui::SeparatorText(Tr("Slots"));
    ParentChange change;
    ImGui::BeginChild("HUD slots", {0, ImGui::GetTextLineHeightWithSpacing() * 9}, ImGuiChildFlags_Borders);
    if (ImGui::Selectable(Label("Screen"), selected.empty()))
    {
        selected.clear();
    }
    DropTarget("", change);
    ImGui::Indent();
    List(hud.slots, selected, change);
    ImGui::Unindent();
    ImGui::EndChild();
    if (!change.id.empty())
    {
        Reparent(change.id, change.parent, screen);
        return;
    }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##standardHud", Tr("Add standard HUD")))
    {
        bool added = false;
        for (const auto& entry : StandardHud::Catalog())
        {
            const auto& standard = entry.preset;
            const auto name = std::string(Tr(entry.displayName)) + "  (" + standard.id + ")";
            ImGui::BeginDisabled(hud.Find(standard.id) != nullptr);
            if (ImGui::Selectable(name.c_str()))
            {
                added = AddStandardSlot(standard.id);
            }
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
        if (added)
        {
            return;
        }
    }
    const auto location = Locate(hud.slots, selected);
    auto* slot = location.Slot();
    const bool nested = slot && slot->CanParent();
    ImGui::SetNextItemWidth(130);
    ImGui::Combo("##newType", &newType, kinds, IM_ARRAYSIZE(kinds));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-(ImGui::CalcTextSize(Tr("+ Child")).x + ImGui::GetStyle().FramePadding.x * 2 +
                                  ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##slotID", Tr("New slot ID"), &newId);
    ImGui::SameLine();
    if (ImGui::Button(nested ? Label("+ Child") : Label("+ Slot")))
    {
        AddSlot();
        return;
    }
    if (slot)
    {
        ImGui::SeparatorText(Tr("Inspector"));
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s   /   %s", slot->id.c_str(), kinds[static_cast<int>(slot->type)]);
        if (editor::DangerButton(Label("Delete slot...")))
        {
            deleteTarget = selected;
            ImGui::OpenPopup(Label("Delete?"));
        }
    }
    if (ImGui::BeginPopupModal(Label("Delete?"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        // 別ウィンドウのキャンバスで選択が変わった場合は削除を取り消す。
        if (!slot || selected != deleteTarget)
        {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        ImGui::Text("%s", slot->id.c_str());
        ImGui::TextUnformatted(Tr(slot->children.empty() ? "Delete this slot?" :
                                  "Delete this slot and all its children?"));
        const bool remove = editor::DangerButton(Label("Delete"));
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")) || remove)
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        if (remove)
        {
            DeleteSelected();
            return;
        }
    }
    if (!slot)
    {
        return;
    }
    const std::string parent(location.parent);
    if (ImGui::BeginCombo(Label("Parent"), parent.empty() ? Tr("Screen") : parent.c_str()))
    {
        if (ImGui::Selectable(Label("Screen (root)"), parent.empty()))
        {
            change = {selected, ""};
        }
        ParentOptions(hud.slots, selected, parent, change);
        ImGui::EndCombo();
    }
    if (!change.id.empty())
    {
        Reparent(change.id, change.parent, screen);
        return;
    }
    if (slot->type == HudSlotType::Image)
    {
        ImageInspector(*slot);
    }
    if (slot->type == HudSlotType::MessageBox)
    {
        auto& style = slot->message;
        if (ImGui::Checkbox(Label("Default Background"), &style.showBackground))
        {
            Changed();
        }
        ImGui::SetItemTooltip("%s", Tr("Shows the standard background. Does not affect text or child images."));
        if (ImGui::Checkbox(Label("Default Border"), &style.showBorder))
        {
            Changed();
        }
        ImGui::SetItemTooltip("%s", Tr("Shows the standard border. Does not affect text or child images."));
        ImGui::Checkbox(Label("Sample Text"), &showSample);
        ImGui::SetItemTooltip("%s", Tr("Shows the first page. Sample text is not saved."));
        if (showSample)
        {
            ImGui::InputTextMultiline("##sample", &sampleText, {-1, ImGui::GetTextLineHeight() * 3.5f});
            if (samplePages == 0 && !sampleText.empty())
            {
                ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("The text does not fit. Adjust the padding or box size."));
            }
            if (samplePages > 1)
            {
                ImGui::TextDisabled(Tr("Page 1 / %d"), samplePages);
            }
        }
        auto pair = [&](const char* label, Vector2& v, float minimum) {
            float xy[] = {v.x, v.y};
            if (ImGui::DragFloat2(label, xy, 1.f, minimum, 16384, "%.1f", ImGuiSliderFlags_AlwaysClamp))
            {
                v.Set(xy[0], xy[1]);
                Changed();
            }
        };
        pair(Label("Text Offset X/Y"), style.textOffset, -16384);
        pair(Label("Padding L/T"), style.start, 0);
        pair(Label("Padding R/B"), style.end, 0);
        ImGui::Separator();
    }
    if (slot->type == HudSlotType::Panel && parent.empty() && slot->children.empty() && !slot->widget)
    {
        MenuInspector(*slot);
    }
    if (!slot->menu && (slot->type == HudSlotType::Panel || slot->type == HudSlotType::Text || slot->type == HudSlotType::Gauge))
    {
        WidgetInspector(*slot);
    }
    auto& l = slot->layout;
    int anchor = static_cast<int>(l.anchor);
    if (ImGui::Combo(Label("Anchor"), &anchor, anchors, IM_ARRAYSIZE(anchors)))
    {
        l.anchor = static_cast<UIAnchor>(anchor);
        Changed();
    }
    float offset[] = {l.offset.x, l.offset.y};
    if (ImGui::DragFloat2(Label("Offset"), offset, 1.f, 0, 0, "%.1f"))
    {
        l.offset.Set(offset[0], offset[1]);
        Changed();
    }
    float size[] = {l.size.x, l.size.y};
    if (ImGui::DragFloat2(Label("Size"), size, 1.f, 1, 16384, "%.1f", ImGuiSliderFlags_AlwaysClamp))
    {
        l.size.Set(size[0], size[1]);
        Changed();
    }
    if (l.stretch != UIStretch::None)
    {
        ImGui::TextDisabled("%s", Tr("Stretched axes use margins instead of size."));
        float margin[] = {l.stretchMargin.x, l.stretchMargin.y};
        if (ImGui::DragFloat2(Label("Stretch margin"), margin, .5f, 0, 0, "%.1f"))
        {
            l.stretchMargin.Set(margin[0], margin[1]);
            Changed();
        }
    }
}

void HudEditor::DrawOverlay(Application& app)
{
    auto* window = app.GetSDLWindow();
    int width = 0, height = 0;
    if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
    {
        return;
    }
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    const auto screen = ImGui::GetIO().DisplaySize;
    const bool focused = SDL_GetMouseFocus() == window && SDL_GetKeyboardFocus() == window;
    DrawCanvas(GetUIRootRect(app.GetRenderer()), Vector2(x * screen.x / width, y * screen.y / height), focused);
}

// HUD の実寸レイアウトをキャンバスに重ね、ポインターの操作をスロットの編集に変換する。
void HudEditor::DrawCanvas(const UIRect& root, Vector2 toolMouse, bool focused)
{
    if (!ready || !showGuides)
    {
        return;
    }
    // 配置・ドラッグはゲーム座標で処理し、描画時だけツール座標へ戻す。
    // どちらも画面全体を等方スケールするので、余白を含むルートの幅から倍率を求められる。
    const auto screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0 || root.size.x <= 0 || root.size.y <= 0)
    {
        return;
    }
    const float scale = screen.x / root.size.x;
    const Vector2 mouse = root.pos + toolMouse * (1.f / scale);
    const auto toTool = [&](Vector2 point) {
        const auto p = (point - root.pos) * scale;
        return ImVec2(p.x, p.y);
    };
    std::vector<Box> boxes;
    Collect(boxes, hud.slots, root);
    const bool canPick = focused && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) &&
                         !ImGui::IsAnyItemActive();
    const float hit = 6.f / scale;
    auto handles = [](auto action) {
        for (int v = -1; v <= 1; ++v)
        {
            for (int h = -1; h <= 1; ++h)
            {
                if (h || v)
                {
                    action(h,v);
                }
            }
        }
    };
    if (!focused)
    {
        drag.reset();
    }
    if (canPick && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        drag.reset();
        for (const auto& box : boxes)
        {
            if (box.slot->id != selected)
            {
                continue;
            }
            handles([&](int h, int v) {
                const auto d = mouse - Handle(box.rect,h,v);
                if (std::abs(d.x) <= hit && std::abs(d.y) <= hit)
                {
                    drag = HudDrag{box.rect, box.parent, mouse, h, v};
                }
            });
        }
        if (!drag)
        {
            // 一覧で選択した枠を最優先し、重なった未選択の枠では小さい方を拾う。
            const Box* picked = nullptr;
            for (const auto& box : boxes)
            {
                const auto& r = box.rect;
                if (mouse.x < r.Left() || mouse.x > r.Right() || mouse.y < r.Top() || mouse.y > r.Bottom())
                {
                    continue;
                }
                if (box.slot->id == selected)
                {
                    picked = &box;
                    break;
                }
                if (picked && picked->slot->type == HudSlotType::Image && box.slot->type == HudSlotType::Image)
                {
                    if (box.slot->drawOrder >= picked->slot->drawOrder)
                    {
                        picked = &box;
                    }
                }
                else if (!picked || r.size.x * r.size.y <= picked->rect.size.x * picked->rect.size.y)
                {
                    picked = &box;
                }
            }
            selected.clear();
            if (picked)
            {
                selected = picked->slot->id;
                drag = HudDrag{picked->rect, picked->parent, mouse};
            }
        }
    }
    if (drag && focused)
    {
        if (auto* slot = Find(hud.slots, selected))
        {
            const auto target = drag->Bounds(mouse);
            const auto current = slot->layout.Resolve(drag->parent);
            if ((target.pos - current.pos).LengthSq() > 0.0001f || (target.size - current.size).LengthSq() > 0.0001f)
            {
                drag->Apply(slot->layout, mouse);
                Changed();
                boxes.clear();
                Collect(boxes, hud.slots, root);
            }
        }
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        drag.reset();
    }

    auto* draw = ImGui::GetBackgroundDrawList();
    constexpr auto mint = IM_COL32(100,245,201,255);
    constexpr auto blue = IM_COL32(138,199,255,215);
    auto render = [&](const Box& box, bool active) {
        const auto& r = box.rect;
        const auto a = toTool(r.pos), b = toTool(r.pos + r.size);
        draw->AddRectFilled(a,b,active ? IM_COL32(39,195,159,58) : IM_COL32(57,132,202,26),3);
        draw->AddRect(a,b,active ? mint : blue,3.f,active ? 2.f : 1.f);
        const auto& slice = box.slot->nineSlice;
        if (active && box.slot->type == HudSlotType::Image && slice.enabled &&
            box.slot->texture == measuredTexture && slice.Fits(sourceWidth, sourceHeight))
        {
            constexpr auto gold = IM_COL32(255,206,104,220);
            const float sx = std::min(slice.cornerScale, r.size.x / std::max(1, slice.left + slice.right));
            const float sy = std::min(slice.cornerScale, r.size.y / std::max(1, slice.top + slice.bottom));
            for (float x : {a.x + slice.left * sx * scale, b.x - slice.right * sx * scale})
            {
                draw->AddLine({x,a.y}, {x,b.y}, gold);
            }
            for (float y : {a.y + slice.top * sy * scale, b.y - slice.bottom * sy * scale})
            {
                draw->AddLine({a.x,y}, {b.x,y}, gold);
            }
        }
        if (active && box.slot->type == HudSlotType::MessageBox)
        {
            const auto& style = box.slot->message;
            const auto origin = r.pos + style.start + style.textOffset;
            const auto end = r.pos + r.size - style.end + style.textOffset;
            if (end.x > origin.x && end.y > origin.y)
            {
                draw->AddRect(toTool(origin), toTool(end), IM_COL32(255,206,104,210));
            }
        }
        if (showNames || active)
        {
            std::string label = box.slot->id;
            if (box.slot->type == HudSlotType::Image)
            {
                label += "  [" + std::to_string(box.slot->drawOrder) + "]";
            }
            if (active)
            {
                label += "   " + std::to_string(int(r.size.x)) + " x " + std::to_string(int(r.size.y));
            }
            const auto size = ImGui::CalcTextSize(label.c_str());
            const float top = a.y >= size.y+6 ? a.y-size.y-5 : a.y+2;
            draw->AddRectFilled({a.x,top},{a.x+size.x+10,top+size.y+4},IM_COL32(12,23,34,225),3);
            draw->AddText({a.x+5,top+2},active ? mint : blue,label.c_str());
        }
        if (active)
        {
            handles([&](int h, int v) {
                auto p = toTool(Handle(r,h,v));
                draw->AddRectFilled({p.x-5,p.y-5},{p.x+5,p.y+5},IM_COL32(12,23,34,255));
                draw->AddRectFilled({p.x-4,p.y-4},{p.x+4,p.y+4},mint);
            });
        }
    };
    const Box* active = nullptr;
    for (const auto& box : boxes)
    {
        if (box.slot->id == selected)
        {
            active = &box;
        }
        else
        {
            render(box,false);
        }
    }
    if (active)
    {
        render(*active,true);
    }
}

} // namespace toy::kit::gear
