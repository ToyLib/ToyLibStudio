#include "KitUI/HUD/StandardHud.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>

namespace toy::kit {
namespace {
void ValidateTexture(const std::string& path, const std::string& id)
{
    if (!path.empty() && (!path.starts_with(DefinitionPaths::Prefix(DefinitionPaths::Textures)) ||
        path.ends_with('/') || path.find_first_of("\\:") != std::string::npos ||
        path.find('\0') != std::string::npos || path.find("/../") != std::string::npos || path.ends_with("/..")))
    {
        throw std::runtime_error("Invalid HUD texture: " + id);
    }
}

const HudSlotDesc* FindSlot(const std::vector<HudSlotDesc>& slots, const std::string& id)
{
    for (const auto& slot : slots)
    {
        if (slot.id == id)
        {
            return &slot;
        }
        if (auto* found = FindSlot(slot.children, id))
        {
            return found;
        }
    }
    return nullptr;
}

constexpr std::array types = {"Panel", "Gauge", "Text", "MessageBox", "Image"};
void Place(const std::vector<HudSlotDesc>& slots, const UIRect& parent, std::map<std::string, UIRect>& result)
{
    for (const auto& slot : slots)
    {
        const auto rect = slot.layout.Resolve(parent);
        result.emplace(slot.id, rect);
        Place(slot.children, rect, result);
    }
}
} // namespace

const std::vector<StandardHud::Entry>& StandardHud::Catalog()
{
    static const std::vector<Entry> entries{
        {"Interaction hint", {.id = InteractionHint, .type = HudSlotType::Text,
            .layout = {.anchor = UIAnchor::Bottom, .offset = Vector2(0, -98), .size = Vector2(340, 32)},
            .widget = HudWidgetStyle{.fontSize = 24, .shadow = {.enabled = true}}}},
        {"Dialogue box", {.id = DialogueBox, .type = HudSlotType::MessageBox,
            .layout = {.anchor = UIAnchor::Bottom, .offset = Vector2(0, -24), .size = Vector2(720, 160)}}}
    };
    return entries;
}

const std::vector<HudSlotDesc>& StandardHud::Slots()
{
    static const auto slots = [] {
        std::vector<HudSlotDesc> result;
        for (const auto& entry : Catalog())
        {
            result.push_back(entry.preset);
        }
        return result;
    }();
    return slots;
}

const HudSlotDesc* StandardHud::Find(const std::string& id)
{
    return FindSlot(Slots(), id);
}

const HudSlotDesc* HudLayoutDesc::Find(const std::string& slotId) const
{
    return FindSlot(slots, slotId);
}

std::map<std::string, UIRect> HudLayoutDesc::Resolve(const UIRect& root) const
{
    std::map<std::string, UIRect> result;
    Place(slots, root, result);
    return result;
}

const char* HudSlotTypeName(HudSlotType type) { return types.at(static_cast<size_t>(type)); }

const NameBoardStyle* HudNameBoards::Find(const std::string& character) const
{
    const auto assignment = characters.find(character);
    const auto it = styles.find(assignment == characters.end() ? defaultStyle : assignment->second);
    return it == styles.end() ? nullptr : &it->second;
}

NameBoardDistance HudNameBoards::Distance(const std::string& scene) const
{
    const auto it = scenes.find(scene);
    return it == scenes.end() ? distance : it->second;
}

void HudNameBoards::Rename(const std::string& id, const std::string& next)
{
    if (!DefinitionPaths::ValidId(next) || styles.contains(next) || !styles.contains(id))
    {
        throw std::invalid_argument("Invalid name board style ID");
    }
    const auto old = id;
    styles.emplace(next, styles.at(old));
    styles.erase(old);
    if (defaultStyle == old)
    {
        defaultStyle = next;
    }
    for (auto& [character, style] : characters)
    {
        if (style == old)
        {
            style = next;
        }
    }
}

bool HudNameBoards::Remove(const std::string& id)
{
    if (defaultStyle == id || std::ranges::any_of(characters, [&](const auto& item) { return item.second == id; }))
    {
        return false;
    }
    return styles.erase(id) != 0;
}

void HudNameBoards::Validate() const
{
    auto validDistance = [](NameBoardDistance value)
    {
        return value.maxDistance >= 0 && value.maxDistance <= 1000 &&
               value.fadeDistance >= 0 && value.fadeDistance <= 1000;
    };
    if (!validDistance(distance) || (!defaultStyle.empty() && !styles.contains(defaultStyle)))
    {
        throw std::runtime_error("Invalid name board defaults");
    }
    for (const auto& [id, value] : scenes)
    {
        if (!DefinitionPaths::ValidId(id) || !validDistance(value))
        {
            throw std::runtime_error("Invalid name board distance: " + id);
        }
    }
    for (const auto& [id, style] : characters)
    {
        if (!DefinitionPaths::ValidId(id) || (!style.empty() && !styles.contains(style)))
        {
            throw std::runtime_error("Invalid name board assignment: " + id);
        }
    }
    for (const auto& [id, style] : styles)
    {
        const auto unit = [](float v) { return v >= 0 && v <= 1; };
        const std::filesystem::path path(style.font);
        if (!DefinitionPaths::ValidId(id) || style.fontSize < 1 || style.fontSize > 256 ||
            !unit(style.color.x) || !unit(style.color.y) || !unit(style.color.z) ||
            !path.has_filename() || path.has_root_path() || std::find(path.begin(), path.end(), "..") != path.end() ||
            style.font.find_first_of("\\:") != std::string::npos || style.font.find('\0') != std::string::npos)
        {
            throw std::runtime_error("Invalid name board style: " + id);
        }
    }
}

void HudLockOnMarkers::Validate() const
{
    ValidateTexture(candidate, "lockOnMarkers.candidate");
    ValidateTexture(locked, "lockOnMarkers.locked");
    if (!(size.x > 0 && size.y > 0) || !std::isfinite(size.x) || !std::isfinite(size.y) ||
        !std::isfinite(groundLift))
    {
        throw std::runtime_error("Invalid lock-on marker dimensions");
    }
    if (characters)
    {
        for (const auto& id : *characters)
        {
            if (!DefinitionPaths::ValidId(id))
            {
                throw std::runtime_error("Invalid lock-on marker character: " + id);
            }
        }
    }
}

void HudLayoutDesc::ValidateSlots() const
{
    nameBoards.Validate();
    lockOnMarkers.Validate();
    const auto& hud = *this;
    const HudWidgetStyle widgetDefaults;
    std::set<std::string> ids;
    std::set<Button> triggers;
    if (!hud.pauseMenu.empty() && !DefinitionPaths::ValidId(hud.pauseMenu))
    {
        throw std::runtime_error("Invalid pause menu ID: " + hud.pauseMenu);
    }
    auto visit = [&](auto&& self, const HudSlotDesc& slot) -> void {
        if (slot.id.empty())
        {
            throw std::runtime_error("Missing HUD ID");
        }
        if (!ids.insert(slot.id).second)
        {
            throw std::runtime_error("Duplicate HUD slot: " + slot.id);
        }
        if (const auto* standard = StandardHud::Find(slot.id))
        {
            if (slot.type != standard->type)
            {
                throw std::runtime_error(slot.id + " requires " + HudSlotTypeName(standard->type));
            }
            if (slot.id == StandardHud::InteractionHint &&
                (!slot.widget || slot.widget->text || slot.widget->clockFormat))
            {
                throw std::runtime_error("InteractionHint requires a dynamic Text widget");
            }
        }
        const auto& layout = slot.layout;
        auto finite = [](Vector2 v) { return std::isfinite(v.x) && std::isfinite(v.y); };
        if (static_cast<size_t>(slot.type) >= types.size() ||
            static_cast<size_t>(layout.anchor) > static_cast<size_t>(UIAnchor::BottomRight) ||
            (layout.pivot && static_cast<size_t>(*layout.pivot) > static_cast<size_t>(UIAnchor::BottomRight)) ||
            static_cast<size_t>(layout.stretch) > static_cast<size_t>(UIStretch::Both) ||
            !finite(layout.size) || !finite(layout.offset) || !finite(layout.stretchMargin))
        {
            throw std::runtime_error("Invalid HUD layout: " + slot.id);
        }
        if (layout.size.x <= 0 || layout.size.y <= 0)
        {
            throw std::runtime_error("Invalid HUD size: " + slot.id);
        }
        if ((!slot.CanParent() && !slot.children.empty()) || (slot.type != HudSlotType::Gauge && !slot.label.empty()))
        {
            throw std::runtime_error("Invalid HUD slot: " + slot.id);
        }
        if (slot.menu)
        {
            if (slot.type != HudSlotType::Panel || slot.widget || !slot.children.empty() ||
                !DefinitionPaths::ValidId(slot.menu->id) || slot.menu->buttons.empty() ||
                std::ranges::none_of(hud.slots, [&](const auto& root) { return &root == &slot; }))
            {
                throw std::runtime_error("Menu requires an empty root panel, buttons and a menu ID: " + slot.id);
            }
            for (auto button : slot.menu->buttons)
            {
                if (button >= Button::Count || !triggers.insert(button).second)
                {
                    throw std::runtime_error("Invalid or duplicate menu button: " + slot.id);
                }
            }
        }
        if (slot.widget)
        {
            const auto& style = *slot.widget;
            auto invalid = [&] { throw std::runtime_error("Invalid HUD widget: " + slot.id); };
            auto unit = [](float v) { return v >= 0 && v <= 1; };
            const auto& shadow = style.shadow;
            auto validOffset = [](float value)
            {
                return value >= HudTextShadow::kMinOffset && value <= HudTextShadow::kMaxOffset;
            };
            if ((slot.type != HudSlotType::Text && shadow != HudTextShadow{}) ||
                !unit(shadow.opacity) || !validOffset(shadow.offset.x) || !validOffset(shadow.offset.y))
            {
                invalid();
            }
            if (style.source)
            {
                const auto& source = *style.source;
                if (slot.type != HudSlotType::Gauge || static_cast<size_t>(source.kind) > static_cast<size_t>(HudGaugeSource::Kind::PlayerCooldown) ||
                    (source.kind == HudGaugeSource::Kind::PlayerHP ? !source.resource.empty() :
                     !DefinitionPaths::ValidId(source.resource)))
                {
                    invalid();
                }
            }
            if (style.clockFormat && (slot.type != HudSlotType::Text || style.text || style.clockFormat->empty()))
            {
                invalid();
            }
            if (style.gauge)
            {
                const auto& g = *style.gauge;
                const auto& c = g.alternateColor;
                if (slot.type != HudSlotType::Gauge || !unit(g.threshold) || !unit(c.x) || !unit(c.y) || !unit(c.z))
                {
                    invalid();
                }
            }
            if (slot.type == HudSlotType::Image || slot.type == HudSlotType::MessageBox ||
                (style.text && slot.type != HudSlotType::Text) || (style.alpha != widgetDefaults.alpha && slot.type != HudSlotType::Panel) ||
                (slot.type == HudSlotType::Panel && (style.font != widgetDefaults.font || style.fontSize != widgetDefaults.fontSize)) ||
                !unit(style.alpha) || !unit(style.color.x) || !unit(style.color.y) || !unit(style.color.z) ||
                style.fontSize < 1 || style.fontSize > 256)
            {
                invalid();
            }
            const std::filesystem::path path(style.font);
            if (path.has_root_path() || !path.has_filename() || style.font.find_first_of("\\:") != std::string::npos ||
                style.font.find('\0') != std::string::npos || std::find(path.begin(), path.end(), "..") != path.end())
            {
                invalid();
            }
        }
        if (slot.type == HudSlotType::Image)
        {
            ValidateTexture(slot.texture, slot.id);
            const auto& slice = slot.nineSlice;
            auto edge = [](int n) { return n >= 0 && n <= 16384; };
            if ((!slot.capturePreset.empty() && (!DefinitionPaths::ValidId(slot.capturePreset) || !slot.captureId.empty())) ||
                (!slot.captureId.empty() && !DefinitionPaths::ValidId(slot.captureId)) ||
                ((!slot.capturePreset.empty() || !slot.captureId.empty()) && (!slot.texture.empty() || slice != HudNineSlice{})) ||
                !edge(slice.left) || !edge(slice.top) || !edge(slice.right) || !edge(slice.bottom) ||
                !(slice.cornerScale >= .01f && slice.cornerScale <= 100.f))
            {
                throw std::runtime_error("Invalid HUD image: " + slot.id);
            }
        }
        if (slot.type == HudSlotType::MessageBox)
        {
            const auto& m = slot.message;
            if (!finite(m.textOffset) || !finite(m.start) || !finite(m.end) ||
                m.start.x < 0 || m.start.y < 0 || m.end.x < 0 || m.end.y < 0)
            {
                throw std::runtime_error("Invalid message padding: " + slot.id);
            }
        }
        for (const auto& child : slot.children)
        {
            self(self, child);
        }
    };
    for (const auto& slot : hud.slots)
    {
        visit(visit, slot);
    }
}

void HudLayoutDesc::Validate() const
{
    if (id.empty())
    {
        throw std::runtime_error("Missing HUD ID");
    }
    ValidateSlots();
}

} // namespace toy::kit
