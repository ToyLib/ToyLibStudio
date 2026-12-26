#include "../../ProjectDefaultsJson.h"
#include "KitUI/HUD/HudLayoutDesc.h"
#include "KitEvent/EventDesc.h"
#include "../../JsonKeys.h"
#include "../../JsonDocument.h"
#include "Engine/Core/Application.h"
#include "UI/MessageBoxActor.h"
#include "KitCore/DefinitionPaths.h"
#include "json.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
constexpr std::array anchors = {
    "TopLeft", "Top", "TopRight", "Left", "Center", "Right", "BottomLeft", "Bottom", "BottomRight"
};
constexpr std::array stretches = {"None", "Horizontal", "Vertical", "Both"};
constexpr std::array sources = {"PlayerHP", "PlayerResource", "PlayerCooldown"};
constexpr std::array types = {"Panel", "Gauge", "Text", "MessageBox", "Image"};

template<class T, size_t N>
T Decode(const std::string& name, const std::array<const char*, N>& names)
{
    for (size_t i = 0; i < N; ++i)
    {
        if (name == names[i])
        {
            return static_cast<T>(i);
        }
    }
    throw std::runtime_error("Unknown HUD layout option: " + name);
}

std::string Id(const Json& value)
{
    auto id = value.at("id").get<std::string>();
    if (id.empty())
    {
        throw std::runtime_error("Missing HUD ID");
    }
    return id;
}

Vector2 Pair(const Json& value)
{
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number())
    {
        throw std::runtime_error("Expected two HUD coordinates");
    }
    Vector2 v(value[0].get<float>(), value[1].get<float>());
    if (!std::isfinite(v.x) || !std::isfinite(v.y))
    {
        throw std::runtime_error("Invalid HUD coordinates");
    }
    return v;
}

std::vector<HudMenuItem> ReadMenuItems(const Json& items)
{
    if (!items.is_array()) throw std::runtime_error("Expected HUD menu items");
    std::vector<HudMenuItem> result;
    for (const auto& item : items)
    {
        detail::CheckKeys(item, {"label", "event", "question"});
        result.push_back({item.at("label"), item.value("event", ""), item.value("question", "")});
    }
    return result;
}

Json WriteMenuItems(const std::vector<HudMenuItem>& items)
{
    Json result = Json::array();
    for (const auto& item : items)
    {
        Json row{{"label", item.label}};
        if (!item.event.empty()) row["event"] = item.event;
        if (!item.question.empty()) row["question"] = item.question;
        result.push_back(std::move(row));
    }
    return result;
}

HudWidgetStyle ReadWidget(const Json& data, const HudSlotDesc& slot)
{
    auto invalid = [&] { throw std::runtime_error("Invalid HUD widget: " + slot.id); };
    if (!data.is_object())
    {
        invalid();
    }
    detail::CheckKeys(data, {"color", "alpha", "text", "font", "fontSize", "clockFormat", "gauge", "source"});
    HudWidgetStyle style;
    if (data.contains("source"))
    {
        const auto& source = data.at("source");
        detail::CheckKeys(source, {"type", "resource"});
        style.source = HudGaugeSource{Decode<HudGaugeSource::Kind>(source.at("type"), sources),
                                      source.value("resource", "")};
    }
    if (data.contains("clockFormat")) style.clockFormat = data.at("clockFormat").get<std::string>();
    if (data.contains("gauge"))
    {
        const auto& settings = data.at("gauge");
        detail::CheckKeys(settings, {"threshold", "alternateColor", "progress", "waiting", "ready"});
        const auto& rgb = settings.at("alternateColor");
        if (!rgb.is_array() || rgb.size() != 3 || !rgb[0].is_number() || !rgb[1].is_number() ||
            !rgb[2].is_number() || (settings.contains("threshold") && !settings.at("threshold").is_number())) invalid();
        style.gauge = HudGaugeStyle{settings.value("threshold", .3f), Vector3(rgb[0], rgb[1], rgb[2]),
                                    settings.value("progress", false), settings.value("waiting", ""), settings.value("ready", "")};
    }
    if (data.contains("color"))
    {
        const auto& rgb = data.at("color");
        if (!rgb.is_array() || rgb.size() != 3)
        {
            invalid();
        }
        for (const auto& v : rgb)
        {
            if (!v.is_number() || !(v.get<double>() >= 0 && v.get<double>() <= 1))
            {
                invalid();
            }
        }
        style.color = Vector3(rgb[0], rgb[1], rgb[2]);
    }
    if (data.contains("alpha"))
    {
        const auto& alpha = data.at("alpha");
        if (slot.type != HudSlotType::Panel || !alpha.is_number())
        {
            invalid();
        }
        style.alpha = alpha.get<float>();
    }
    if (data.contains("text"))
    {
        style.text = data.at("text").get<std::string>();
    }
    if (slot.type == HudSlotType::Panel && (data.contains("font") || data.contains("fontSize")))
    {
        invalid();
    }
    if (data.contains("fontSize"))
    {
        const auto& size = data.at("fontSize");
        if (!size.is_number_integer() || size.get<double>() < 1 || size.get<double>() > 256)
        {
            invalid();
        }
        style.fontSize = size.get<int>();
    }
    if (data.contains("font"))
    {
        style.font = data.at("font").get<std::string>();
    }
    return style;
}

// HUD の子階層を再帰的に復元する。全階層の ID と値は復元後に C++ 定義と共通の規則で検査する。
std::vector<HudSlotDesc> ReadSlots(const Json& items)
{
    std::vector<HudSlotDesc> slots;
    for (const auto& item : items.get_ref<const Json::array_t&>())
    {
        auto& slot = slots.emplace_back();
        slot.id = Id(item);
        detail::CheckKeys(item, {"id", "type", "layout", "texture", "captureId", "capturePreset", "nineSlice",
                                 "drawOrder", "showBackground", "showBorder", "padding", "textOffset",
                                 "widget", "label", "children", "menu"});
        try
        {
            slot.type = Decode<HudSlotType>(item.at("type").get<std::string>(), types);
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error(slot.id + ": " + e.what());
        }
        auto& layout = slot.layout;
        const auto& source = item.at("layout");
        detail::CheckKeys(source, {"anchor", "pivot", "offset", "stretch", "stretchMargin", "size"});
        if (source.contains("anchor"))
        {
            layout.anchor = Decode<UIAnchor>(source.at("anchor").get<std::string>(), anchors);
        }
        if (source.contains("pivot"))
        {
            layout.pivot = Decode<UIAnchor>(source.at("pivot").get<std::string>(), anchors);
        }
        if (source.contains("offset"))
        {
            layout.offset = Pair(source.at("offset"));
        }
        if (source.contains("stretch"))
        {
            layout.stretch = Decode<UIStretch>(source.at("stretch").get<std::string>(), stretches);
        }
        if (source.contains("stretchMargin"))
        {
            layout.stretchMargin = Pair(source.at("stretchMargin"));
        }
        layout.size = Pair(source.at("size"));
        if (slot.type == HudSlotType::Image)
        {
            slot.texture = item.value("texture", slot.texture);
            slot.captureId = item.value("captureId", slot.captureId);
            slot.capturePreset = item.value("capturePreset", slot.capturePreset);
            if ((!slot.capturePreset.empty() || !slot.captureId.empty()) && item.contains("nineSlice"))
            {
                throw std::runtime_error("Invalid HUD capture source: " + slot.id);
            }
            if (item.contains("nineSlice"))
            {
                const auto& data = item.at("nineSlice");
                detail::CheckKeys(data, {"enabled", "border", "cornerScale"});
                auto& slice = slot.nineSlice;
                slice.enabled = data.value("enabled", true);
                const auto& edges = data.at("border");
                if (!edges.is_array() || edges.size() != 4)
                {
                    throw std::runtime_error("Expected four slice borders: " + slot.id);
                }
                for (const auto& edge : edges)
                {
                    if (!edge.is_number_integer() || edge.get<double>() < 0 || edge.get<double>() > 16384)
                    {
                        throw std::runtime_error("Invalid slice border: " + slot.id);
                    }
                }
                slice.left = edges[0].get<int>();
                slice.top = edges[1].get<int>();
                slice.right = edges[2].get<int>();
                slice.bottom = edges[3].get<int>();
                if (data.contains("cornerScale"))
                {
                    const auto& scale = data.at("cornerScale");
                    if (!scale.is_number())
                    {
                        throw std::runtime_error("Invalid slice corner scale: " + slot.id);
                    }
                    slice.cornerScale = scale.get<float>();
                }
            }
            if (item.contains("drawOrder"))
            {
                const auto& order = item.at("drawOrder");
                if (!order.is_number_integer() || order.get<double>() < std::numeric_limits<int>::min() ||
                    order.get<double>() > std::numeric_limits<int>::max())
                {
                    throw std::runtime_error("Invalid HUD draw order: " + slot.id);
                }
                slot.drawOrder = order.get<int>();
            }
        }
        if (slot.type == HudSlotType::MessageBox)
        {
            auto& style = slot.message;
            style.showBackground = item.value("showBackground", style.showBackground);
            style.showBorder = item.value("showBorder", style.showBorder);
            if (item.contains("padding"))
            {
                const auto& pad = item.at("padding");
                detail::CheckKeys(pad, {"topLeft", "bottomRight"});
                style.start = Pair(pad.at("topLeft"));
                style.end = Pair(pad.at("bottomRight"));
            }
            if (item.contains("textOffset"))
            {
                style.textOffset = Pair(item.at("textOffset"));
            }
        }
        if (item.contains("menu"))
        {
            const auto& data = item.at("menu");
            detail::CheckKeys(data, {"buttons", "items"});
            auto& menu = slot.menu.emplace();
            menu.items = ReadMenuItems(data.at("items"));
            for (const auto& name : data.at("buttons").get<std::vector<std::string>>())
            {
                size_t i = 0;
                while (i < static_cast<size_t>(Button::Count) && name != InputName(Button(i))) ++i;
                if (i == static_cast<size_t>(Button::Count)) throw std::runtime_error("Unknown HUD button: " + name);
                menu.buttons.push_back(Button(i));
            }
        }
        if (item.contains("widget"))
        {
            slot.widget = ReadWidget(item.at("widget"), slot);
        }
        if (item.contains("label"))
        {
            if (slot.type != HudSlotType::Gauge)
            {
                throw std::runtime_error("Only gauges have labels: " + slot.id);
            }
            slot.label = item.at("label").get<std::string>();
        }
        if (item.contains("children"))
        {
            if (!slot.CanParent())
            {
                throw std::runtime_error("Invalid HUD parent: " + slot.id);
            }
            slot.children = ReadSlots(item.at("children"));
        }
    }
    return slots;
}

// 子階層を保ったまま各スロットを JSON に戻し、種類固有の設定も対応する要素へ書き出す。
Json WriteSlots(const std::vector<HudSlotDesc>& slots)
{
    const HudSlotDesc defaults;
    const HudWidgetStyle widgetDefaults;
    auto differs = [](Vector2 a, Vector2 b) { return a.x != b.x || a.y != b.y; };
    Json entries = Json::array();
    for (const auto& slot : slots)
    {
        const auto& l = slot.layout;
        Json layout = {{"size", {l.size.x, l.size.y}}};
        if (l.anchor != defaults.layout.anchor)
        {
            layout["anchor"] = anchors.at(static_cast<size_t>(l.anchor));
        }
        if (differs(l.offset, defaults.layout.offset))
        {
            layout["offset"] = {l.offset.x, l.offset.y};
        }
        if (l.pivot)
        {
            layout["pivot"] = anchors.at(static_cast<size_t>(*l.pivot));
        }
        if (l.stretch != defaults.layout.stretch)
        {
            layout["stretch"] = stretches.at(static_cast<size_t>(l.stretch));
        }
        if (differs(l.stretchMargin, defaults.layout.stretchMargin))
        {
            layout["stretchMargin"] = {l.stretchMargin.x, l.stretchMargin.y};
        }
        Json entry = {{"id", slot.id}, {"type", types.at(static_cast<size_t>(slot.type))}, {"layout", layout}};
        if (slot.type == HudSlotType::Image)
        {
            if (!slot.capturePreset.empty())
            {
                entry["capturePreset"] = slot.capturePreset;
            }
            else if (!slot.captureId.empty())
            {
                entry["captureId"] = slot.captureId;
            }
            else if (!slot.texture.empty())
            {
                entry["texture"] = slot.texture;
            }
            if (slot.drawOrder != defaults.drawOrder)
            {
                entry["drawOrder"] = slot.drawOrder;
            }
            const auto& s = slot.nineSlice;
            if (s != defaults.nineSlice)
            {
                auto& slice = entry["nineSlice"];
                slice["border"] = {s.left, s.top, s.right, s.bottom};
                // nineSlice 自体を指定した場合は enabled の省略が有効を表す。
                if (!s.enabled)
                {
                    slice["enabled"] = false;
                }
                if (s.cornerScale != defaults.nineSlice.cornerScale)
                {
                    slice["cornerScale"] = s.cornerScale;
                }
            }
        }
        if (slot.type == HudSlotType::MessageBox)
        {
            const auto& style = slot.message;
            const auto& base = defaults.message;
            if (style.showBackground != base.showBackground)
            {
                entry["showBackground"] = style.showBackground;
            }
            if (style.showBorder != base.showBorder)
            {
                entry["showBorder"] = style.showBorder;
            }
            if (differs(style.start, base.start) || differs(style.end, base.end))
            {
                entry["padding"] = {{"topLeft", {style.start.x, style.start.y}},
                                    {"bottomRight", {style.end.x, style.end.y}}};
            }
            if (differs(style.textOffset, base.textOffset))
            {
                entry["textOffset"] = {style.textOffset.x, style.textOffset.y};
            }
        }
        if (slot.menu)
        {
            auto& menu = entry["menu"];
            menu["items"] = WriteMenuItems(slot.menu->items);
            for (auto button : slot.menu->buttons) menu["buttons"].push_back(InputName(button));
        }
        if (slot.widget)
        {
            const auto& w = *slot.widget;
            // 空のオブジェクトも標準部品の生成指定。枠だけの場合はキーを作らない。
            auto& data = entry["widget"] = Json::object();
            if (w.source)
            {
                auto& source = data["source"];
                source["type"] = sources.at(static_cast<size_t>(w.source->kind));
                if (!w.source->resource.empty()) source["resource"] = w.source->resource;
            }
            if (w.clockFormat) data["clockFormat"] = *w.clockFormat;
            if (w.gauge)
            {
                const auto& g = *w.gauge;
                auto& settings = data["gauge"];
                settings["alternateColor"] = {g.alternateColor.x, g.alternateColor.y, g.alternateColor.z};
                settings["threshold"] = g.threshold;
                if (g.progress) settings["progress"] = true;
                if (!g.waiting.empty()) settings["waiting"] = g.waiting;
                if (!g.ready.empty()) settings["ready"] = g.ready;
            }
            if (w.color != widgetDefaults.color)
            {
                data["color"] = {w.color.x, w.color.y, w.color.z};
            }
            if (w.alpha != widgetDefaults.alpha)
            {
                data["alpha"] = w.alpha;
            }
            if (w.font != widgetDefaults.font)
            {
                data["font"] = w.font;
            }
            if (w.fontSize != widgetDefaults.fontSize)
            {
                data["fontSize"] = w.fontSize;
            }
            if (w.text)
            {
                data["text"] = *w.text;
            }
        }
        if (!slot.label.empty())
        {
            entry["label"] = slot.label;
        }
        if (!slot.children.empty())
        {
            entry["children"] = WriteSlots(slot.children);
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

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

std::map<std::string, UIRect> HudLayoutDesc::Resolve(const UIRect& root) const
{
    std::map<std::string, UIRect> result;
    Place(slots, root, result);
    return result;
}

const char* HudSlotTypeName(HudSlotType type) { return types.at(static_cast<size_t>(type)); }

static void ValidateSlots(const HudLayoutDesc& hud)
{
    const HudWidgetStyle widgetDefaults;
    std::set<std::string> ids;
    std::set<Button> triggers;
    auto validateItem = [](const HudMenuItem& item, bool pause) {
        if (item.label.empty() || (pause && item.event.empty()) || (!pause && !item.question.empty()) ||
            (!item.event.empty() && !EventDesc::ValidName(item.event)))
            throw std::runtime_error("Invalid HUD menu item: " + item.label);
    };
    for (const auto& item : hud.pauseItems) validateItem(item, true);
    auto visit = [&](auto&& self, const HudSlotDesc& slot) -> void {
        if (slot.id.empty())
        {
            throw std::runtime_error("Missing HUD ID");
        }
        if (!ids.insert(slot.id).second)
        {
            throw std::runtime_error("Duplicate HUD slot: " + slot.id);
        }
        const auto& layout = slot.layout;
        auto finite = [](Vector2 v) { return std::isfinite(v.x) && std::isfinite(v.y); };
        if (static_cast<size_t>(slot.type) >= types.size() ||
            static_cast<size_t>(layout.anchor) >= anchors.size() ||
            (layout.pivot && static_cast<size_t>(*layout.pivot) >= anchors.size()) ||
            static_cast<size_t>(layout.stretch) >= stretches.size() ||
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
                slot.menu->items.empty() || slot.menu->buttons.empty() ||
                std::ranges::none_of(hud.slots, [&](const auto& root) { return &root == &slot; }))
                throw std::runtime_error("Menu requires an empty root panel, buttons and items: " + slot.id);
            for (auto button : slot.menu->buttons)
                if (button >= Button::Count || !triggers.insert(button).second)
                    throw std::runtime_error("Invalid or duplicate menu button: " + slot.id);
            for (const auto& item : slot.menu->items) validateItem(item, false);
        }
        if (slot.widget)
        {
            const auto& style = *slot.widget;
            auto invalid = [&] { throw std::runtime_error("Invalid HUD widget: " + slot.id); };
            auto unit = [](float v) { return v >= 0 && v <= 1; };
            if (style.source)
            {
                const auto& source = *style.source;
                if (slot.type != HudSlotType::Gauge || static_cast<size_t>(source.kind) >= sources.size() ||
                    (source.kind == HudGaugeSource::Kind::PlayerHP ? !source.resource.empty() :
                     !DefinitionPaths::ValidId(source.resource))) invalid();
            }
            if (style.clockFormat && (slot.type != HudSlotType::Text || style.text || style.clockFormat->empty())) invalid();
            if (style.gauge)
            {
                const auto& g = *style.gauge;
                const auto& c = g.alternateColor;
                if (slot.type != HudSlotType::Gauge || !unit(g.threshold) || !unit(c.x) || !unit(c.y) || !unit(c.z)) invalid();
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
            if (!slot.texture.empty())
            {
                const auto& path = slot.texture;
                if (!path.starts_with(DefinitionPaths::Prefix(DefinitionPaths::Textures)) || path.ends_with('/') ||
                    path.find_first_of("\\:") != std::string::npos || path.find('\0') != std::string::npos ||
                    path.find("/../") != std::string::npos || path.ends_with("/.."))
                {
                    throw std::runtime_error("Invalid HUD texture: " + slot.id);
                }
            }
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

void ValidateHudLayout(const HudLayoutDesc& hud)
{
    if (hud.id.empty())
    {
        throw std::runtime_error("Missing HUD ID");
    }
    ValidateSlots(hud);
}

static HudLayoutDesc DecodeHudLayout(const Json& data, bool prototype)
{
    detail::CheckKeys(data, {"version", "id", "slots", "pauseItems"});
    if ((!prototype || data.contains("version")) && data.at("version") != 1)
    {
        throw std::runtime_error("Unsupported HUD version");
    }
    HudLayoutDesc hud;
    if (data.contains("pauseItems")) hud.pauseItems = ReadMenuItems(data.at("pauseItems"));
    hud.id = prototype ? data.value("id", hud.id) : Id(data);
    if (!prototype || data.contains("slots"))
    {
        hud.slots = ReadSlots(data.at("slots"));
    }
    ValidateSlots(hud);
    return hud;
}

HudLayoutDesc detail::DecodeHudDefaults(const Json& data)
{
    return DecodeHudLayout(data, true);
}

HudLayoutDesc ParseHudLayout(const std::string& json)
{
    return DecodeHudLayout(Json::parse(json), false);
}

HudAssignment LoadHudAssignment(const DefinitionPaths& paths, const std::string& sceneID)
{
    if (!DefinitionPaths::ValidId(sceneID))
    {
        throw std::runtime_error("Invalid HUD scene ID");
    }
    if (paths.DataRoot().empty()) throw std::runtime_error("HUD assignment requires a definition root");
    HudAssignment result{paths.Resolve(DefinitionPaths::Scene(sceneID) / DefinitionPaths::HudAssignmentFile), sceneID, {}};
    if (!std::filesystem::exists(result.path))
    {
        return result;
    }
    std::ifstream input(result.path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open scene HUD assignment");
    }
    result.source.assign(std::istreambuf_iterator<char>(input), {});
    const auto data = Json::parse(result.source);
    detail::CheckKeys(data, {"version", "hudID"});
    if (data.at("version") != 1)
    {
        throw std::runtime_error("Unsupported scene HUD version");
    }
    result.hudID = data.at("hudID").get<std::string>();
    if (!DefinitionPaths::ValidId(result.hudID))
    {
        throw std::runtime_error("Invalid scene HUD ID");
    }
    return result;
}

void SaveHudAssignment(const DefinitionPaths& paths, const std::string& sceneID,
                       const HudAssignment& original, const std::string& hudID)
{
    if (!DefinitionPaths::ValidId(hudID))
    {
        throw std::runtime_error("Invalid HUD ID");
    }
    const auto current = LoadHudAssignment(paths, sceneID);
    if (current.path != original.path || current.source != original.source)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before assigning.");
    }
    const auto target = paths.Resolve(DefinitionPaths::HUD(hudID));
    if (hudID != sceneID || std::filesystem::exists(target))
    {
        LoadHudLayout(target);
    }
    if (current.hudID != hudID)
    {
        const Json data = {{"version", 1}, {"hudID", hudID}};
        const bool saved = detail::SaveJsonFromText(current.path, data, current.source);
        if (!saved)
        {
            throw std::runtime_error("Cannot save scene HUD assignment");
        }
    }
}

HudLayoutDesc LoadSceneHud(const DefinitionPaths& paths, const std::string& sceneID)
{
    const auto assignment = LoadHudAssignment(paths, sceneID);
    const auto path = paths.Resolve(DefinitionPaths::HUD(assignment.hudID));
    if (assignment.hudID == sceneID && !std::filesystem::exists(path))
    {
        return {};
    }
    return LoadHudLayout(path);
}

HudLayoutDesc LoadHudLayout(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open HUD: " + file.string());
    }
    return ParseHudLayout(std::string(std::istreambuf_iterator<char>(input), {}));
}

static Json EncodeHudLayout(const HudLayoutDesc& hud, bool prototype = false)
{
    if (prototype)
    {
        ValidateSlots(hud);
    }
    else
    {
        ValidateHudLayout(hud);
    }
    Json data{{"version", 1}, {"id", hud.id}, {"slots", WriteSlots(hud.slots)}};
    if (!hud.pauseItems.empty()) data["pauseItems"] = WriteMenuItems(hud.pauseItems);
    return data;
}

Json detail::EncodeHudDefaults(const HudLayoutDesc& hud)
{
    return EncodeHudLayout(hud, true);
}

std::string HudLayoutJson(const HudLayoutDesc& hud)
{
    return EncodeHudLayout(hud).dump(2) + "\n";
}

void SaveHudLayout(const std::filesystem::path& file, const HudLayoutDesc& hud, const std::string& original)
{
    const auto data = EncodeHudLayout(hud);
    const bool saved = detail::SaveJsonFromText(file, data, original);
    if (!saved)
    {
        throw std::runtime_error("Cannot save HUD. Check for external changes and reload.");
    }
}

void HudBindings::Bind(std::string id, HudSlotType type, UIRect fallback, Apply apply, Visible visible, Show show)
{
    auto place = [apply = std::move(apply)](const UIRect& rect, const HudSlotDesc* slot) {
        apply(rect, slot ? slot->label : std::string{});
    };
    bindings.insert_or_assign(std::move(id), Binding{type, fallback, std::move(place), std::move(visible), std::move(show)});
    visibilityDirty = true;
}

void HudMessageStyle::ApplyTo(MessageBoxActor& box, const UIRect& rect) const
{
    box.SetFrameVisible(showBackground, showBorder);
    box.SetTextInsets(start, end, textOffset);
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
                style.ApplyTo(*current, rect);
            }
        },
        [resolve] {
            auto* current = resolve();
            return current && current->IsOpen() && current->IsEnabled();
        });
}

void HudBindings::BindMessageBox(std::string id, UIRect fallback, ApplyMessageBox apply, Visible visible)
{
    auto place = [apply = std::move(apply)](const UIRect& rect, const HudSlotDesc* slot) {
        apply(rect, slot ? slot->message : HudMessageStyle{});
    };
    bindings.insert_or_assign(std::move(id), Binding{HudSlotType::MessageBox, fallback, std::move(place), std::move(visible), {}});
    visibilityDirty = true;
}

void HudBindings::SetLayout(HudLayoutDesc layout, const UIRect& root)
{
    current = std::move(layout);
    if (createWidget)
    {
        SyncWidgets();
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
