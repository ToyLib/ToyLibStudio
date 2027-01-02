#include "KitUI/HUD/HudBindings.h"
#include "Engine/Core/Application.h"
#include "UI/MessageBoxActor.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

void HudBindings::CheckBindingId(const std::string& id) const
{
    if (!installingLayout && StandardHud::Find(id))
    {
        throw std::invalid_argument("Reserved HUD ID: " + id);
    }
}

void HudBindings::Bind(std::string id, HudSlotType type, UIRect fallback, Apply apply, Visible visible, Show show)
{
    CheckBindingId(id);
    auto place = [apply = std::move(apply)](const UIRect& rect, const HudSlotDesc* slot) {
        apply(rect, slot ? slot->label : std::string{});
    };
    bindings.insert_or_assign(std::move(id), Binding{type, fallback, std::move(place), std::move(visible), std::move(show)});
    visibilityDirty = true;
}

void ApplyHudMessageStyle(MessageBoxActor& box, const UIRect& rect, const HudMessageStyle& style)
{
    box.SetFrameVisible(style.showBackground, style.showBorder);
    box.SetTextInsets(style.start, style.end, style.textOffset);
    box.SetLayout(UILayout::FromRect(rect, GetUIRootRect(box.GetApp()->GetRenderer())));
}

void HudBindings::BindMessageBox(std::string id, MessageBoxActor* box)
{
    if (!box)
    {
        throw std::invalid_argument("BindMessageBox requires a MessageBoxActor");
    }
    const auto resolve = [handle = box->GetHandle()] {
        return static_cast<MessageBoxActor*>(handle.Resolve());
    };
    BindMessageBox(
        std::move(id), box->GetRect(),
        [resolve](const UIRect &rect, const HudMessageStyle &style) {
            if (auto *current = resolve())
            {
                ApplyHudMessageStyle(*current, rect, style);
            }
        },
        [resolve] {
            auto* current = resolve();
            // ShowAuto は UI スタックに積まない。通常会話の閉じ始めは従来どおり子画像を隠す。
            return current && current->IsEnabled() && current->GetScreenState() != UIScreenState::Closing;
        });
}

void HudBindings::BindMessageBox(std::string id, UIRect fallback, ApplyMessageBox apply, Visible visible)
{
    CheckBindingId(id);
    auto place = [apply = std::move(apply)](const UIRect& rect, const HudSlotDesc* slot) {
        apply(rect, slot ? slot->message : HudMessageStyle{});
    };
    bindings.insert_or_assign(std::move(id), Binding{HudSlotType::MessageBox, fallback, std::move(place), std::move(visible), {}});
    visibilityDirty = true;
}

void HudBindings::SetLayout(HudLayoutDesc layout, const UIRect& root)
{
    if (syncActorHud)
    {
        syncActorHud(layout);
    }
    current = std::move(layout);
    // 自動生成の間だけ予約 ID を登録できる。更新コールバックには許可しない。
    {
        struct Reset { bool& flag; ~Reset() { flag = false; } } reset{installingLayout};
        installingLayout = true;
        if (syncStandardHud)
        {
            syncStandardHud(current);
        }
        if (createWidget)
        {
            SyncWidgets();
        }
    }
    UpdateValues();
    Refresh(root);
}

void HudBindings::Resize(const UIRect& root)
{
    if ((root.pos - lastRoot.pos).LengthSq() || (root.size - lastRoot.size).LengthSq())
    {
        Refresh(root);
    }
}

void HudBindings::Refresh(const UIRect& root)
{
    lastRoot = root;
    const auto rects = current.Resolve(root);
    imagesChanged = imagesChanged || !images.empty();
    images.clear();
    std::map<std::string, const HudSlotDesc*> slots;
    auto collect = [&](auto& self, const std::vector<HudSlotDesc>& items) -> void {
        for (const auto& slot : items)
        {
            slots.emplace(slot.id, &slot);
            if (slot.type == HudSlotType::Image && (!slot.texture.empty() || !slot.captureId.empty() || !slot.capturePreset.empty()))
            {
                images.push_back({slot.texture, slot.drawOrder, rects.at(slot.id), slot.id, true, slot.nineSlice, slot.captureId, slot.capturePreset});
            }
            self(self, slot.children);
        }
    };
    collect(collect, current.slots);
    std::stable_sort(images.begin(), images.end(), [](const auto& a, const auto& b) {
        return a.drawOrder < b.drawOrder;
    });
    imagesChanged = imagesChanged || !images.empty();
    for (auto& [id, binding] : bindings)
    {
        auto it = slots.find(id);
        if (it != slots.end() && it->second->type == binding.type)
        {
            binding.apply(rects.at(id), it->second);
        }
        else
        {
            binding.apply(binding.fallback, nullptr);
        }
    }
    if (!preview.id.empty())
    {
        const auto it = slots.find(preview.id);
        if (it == slots.end() || it->second->type != HudSlotType::MessageBox)
        {
            SetMessagePreview({}, {});
        }
        else
        {
            preview.rect = rects.at(preview.id);
            preview.style = it->second->message;
            preview.changed = true;
        }
    }
    visibilityDirty = true;
    UpdateVisibility();
}

void HudBindings::SetMessagePreview(const std::string& id, const std::string& text)
{
    if (id == preview.id && text == preview.text)
    {
        return;
    }
    const bool targetChanged = id != preview.id;
    preview.id = id;
    preview.text = text;
    preview.pages = -1;
    preview.changed = true;
    if (targetChanged && !id.empty())
    {
        Refresh(lastRoot);
    }
}

void HudBindings::SetImagePreview(bool enabled)
{
    if (!enabled)
    {
        SetMessagePreview({}, {});
    }
    if (imagePreview == enabled)
    {
        return;
    }
    imagePreview = enabled;
    visibilityDirty = true;
    UpdateVisibility();
}

void HudBindings::UpdateVisibility()
{
    for (auto& [id, binding] : bindings)
    {
        const bool local = !binding.visible || binding.visible();
        if (local != binding.local)
        {
            visibilityDirty = true;
        }
        binding.local = local;
    }
    if (!visibilityDirty)
    {
        return;
    }
    visibilityDirty = false;

    // 未配置の部品は親の制約を解除し、自身の表示条件に戻す。
    for (auto& [id, binding] : bindings)
    {
        binding.effective = binding.local;
    }
    std::map<std::string, bool> imageVisibility;
    auto visit = [&](auto& self, const std::vector<HudSlotDesc>& slots, bool parentVisible) -> void {
        for (const auto& slot : slots)
        {
            bool visible = parentVisible;
            auto it = bindings.find(slot.id);
            if (it != bindings.end() && it->second.type == slot.type)
            {
                visible = visible && it->second.local;
                it->second.effective = visible;
            }
            // 共有先に会話の実体がない場合、背景だけを常時表示しない。
            else if (slot.type == HudSlotType::MessageBox)
            {
                visible = false;
            }
            if (slot.type == HudSlotType::Image)
            {
                imageVisibility.emplace(slot.id, visible);
            }
            self(self, slot.children, visible);
        }
    };
    visit(visit, current.slots, true);
    for (auto& [id, binding] : bindings)
    {
        if (binding.show)
        {
            binding.show(binding.effective);
        }
    }
    for (auto& image : images)
    {
        const bool visible = imagePreview || imageVisibility.at(image.id);
        if (image.visible != visible)
        {
            imagesChanged = true;
        }
        image.visible = visible;
    }
}

} // namespace toy::kit
