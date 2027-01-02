#include "GearUI/ChoiceText.h"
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
#include "HudLayout.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

using hud::Find;
using hud::Locate;
using hud::PlaceRect;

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

} // namespace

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
    ImGui::Combo("##newType", &newType, toy::kit::gear::ChoiceText(kinds).data(), IM_ARRAYSIZE(kinds));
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
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s   /   %s", slot->id.c_str(), Tr(kinds[static_cast<int>(slot->type)]));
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
    if (ImGui::Combo(Label("Anchor"), &anchor, toy::kit::gear::ChoiceText(anchors).data(), IM_ARRAYSIZE(anchors)))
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

} // namespace toy::kit::gear
