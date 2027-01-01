#include "KitUI/HUD/HudJson.h"
#include "KitUI/Menu/MenuJson.h"
#include "Asset/Font/TextFont.h"
#include "KitEvent/EventDocument.h"
#include "../../ProjectDefaultsCodec.h"
#include "../../JsonKeys.h"
#include "../../JsonDocument.h"
#include "json.hpp"
#include <array>
#include <SDL3_image/SDL_image.h>
#include <cmath>
#include <limits>
#include <fstream>
#include <stdexcept>

namespace toy::kit {
namespace {
using Json = nlohmann::json;
constexpr std::array anchors = {
    "TopLeft", "Top", "TopRight", "Left", "Center", "Right", "BottomLeft", "Bottom", "BottomRight"
};
constexpr std::array stretches = {"None", "Horizontal", "Vertical", "Both"};
constexpr std::array sources = {"PlayerHP", "PlayerResource", "PlayerCooldown"};
HudSlotType DecodeSlotType(const std::string& name)
{
    for (int i = 0; i <= static_cast<int>(HudSlotType::Image); ++i)
    {
        const auto type = static_cast<HudSlotType>(i);
        if (name == HudSlotTypeName(type))
        {
            return type;
        }
    }
    throw std::runtime_error("Unknown HUD slot type: " + name);
}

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

HudWidgetStyle ReadWidget(const Json& data, const HudSlotDesc& slot)
{
    auto invalid = [&] { throw std::runtime_error("Invalid HUD widget: " + slot.id); };
    if (!data.is_object())
    {
        invalid();
    }
    detail::CheckKeys(data, {"color", "alpha", "text", "font", "fontSize", "clockFormat", "gauge", "source", "shadow"});
    HudWidgetStyle style;
    if (data.contains("shadow"))
    {
        const auto& shadow = data.at("shadow");
        detail::CheckKeys(shadow, {"enabled", "opacity", "offset"});
        if (slot.type != HudSlotType::Text || !shadow.at("opacity").is_number())
        {
            invalid();
        }
        style.shadow.enabled = shadow.at("enabled").get<bool>();
        style.shadow.opacity = shadow.at("opacity").get<float>();
        style.shadow.offset = Pair(shadow.at("offset"));
    }
    if (data.contains("source"))
    {
        const auto& source = data.at("source");
        detail::CheckKeys(source, {"type", "resource"});
        style.source = HudGaugeSource{Decode<HudGaugeSource::Kind>(source.at("type"), sources),
                                      source.value("resource", "")};
    }
    if (data.contains("clockFormat"))
    {
        style.clockFormat = data.at("clockFormat").get<std::string>();
    }
    if (data.contains("gauge"))
    {
        const auto& settings = data.at("gauge");
        detail::CheckKeys(settings, {"threshold", "alternateColor", "progress", "waiting", "ready"});
        const auto& rgb = settings.at("alternateColor");
        if (!rgb.is_array() || rgb.size() != 3 || !rgb[0].is_number() || !rgb[1].is_number() ||
            !rgb[2].is_number() || (settings.contains("threshold") && !settings.at("threshold").is_number()))
        {
            invalid();
        }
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
            slot.type = DecodeSlotType(item.at("type").get<std::string>());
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
            detail::CheckKeys(data, {"buttons", "id"});
            auto& menu = slot.menu.emplace();
            menu.id = data.at("id");
            for (const auto& name : data.at("buttons").get<std::vector<std::string>>())
            {
                size_t i = 0;
                while (i < static_cast<size_t>(Button::Count) && name != InputName(Button(i)))
                {
                    ++i;
                }
                if (i == static_cast<size_t>(Button::Count))
                {
                    throw std::runtime_error("Unknown HUD button: " + name);
                }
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
        Json entry = {{"id", slot.id}, {"type", HudSlotTypeName(slot.type)}, {"layout", layout}};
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
            menu["id"] = slot.menu->id;
            for (auto button : slot.menu->buttons)
            {
                menu["buttons"].push_back(InputName(button));
            }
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
                if (!w.source->resource.empty())
                {
                    source["resource"] = w.source->resource;
                }
            }
            if (w.clockFormat)
            {
                data["clockFormat"] = *w.clockFormat;
            }
            if (w.gauge)
            {
                const auto& g = *w.gauge;
                auto& settings = data["gauge"];
                settings["alternateColor"] = {g.alternateColor.x, g.alternateColor.y, g.alternateColor.z};
                settings["threshold"] = g.threshold;
                if (g.progress)
                {
                    settings["progress"] = true;
                }
                if (!g.waiting.empty())
                {
                    settings["waiting"] = g.waiting;
                }
                if (!g.ready.empty())
                {
                    settings["ready"] = g.ready;
                }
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
            if (w.shadow != widgetDefaults.shadow)
            {
                data["shadow"] = {{"enabled", w.shadow.enabled}, {"opacity", w.shadow.opacity},
                                  {"offset", {w.shadow.offset.x, w.shadow.offset.y}}};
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

} // namespace

static HudLayoutDesc DecodeHudLayout(const Json& data, bool prototype)
{
    detail::CheckKeys(data, {"version", "id", "slots", "pauseMenu", "nameBoards", "lockOnMarkers"});
    if ((!prototype || data.contains("version")) && data.at("version") != 1)
    {
        throw std::runtime_error("Unsupported HUD version");
    }
    HudLayoutDesc hud;
    if (data.contains("lockOnMarkers"))
    {
        const auto& source = data.at("lockOnMarkers");
        detail::CheckKeys(source, {"enabled", "candidate", "locked", "size", "groundLift", "fitToGroundPlane", "characters"});
        auto& markers = hud.lockOnMarkers;
        markers.enabled = source.value("enabled", markers.enabled);
        markers.candidate = source.value("candidate", markers.candidate);
        markers.locked = source.value("locked", markers.locked);
        markers.groundLift = source.value("groundLift", markers.groundLift);
        markers.fitToGroundPlane = source.value("fitToGroundPlane", markers.fitToGroundPlane);
        if (source.contains("size"))
        {
            markers.size = Pair(source.at("size"));
        }
        if (source.contains("characters"))
        {
            const auto& ids = source.at("characters");
            if (!ids.is_array())
            {
                throw std::runtime_error("Expected lock-on marker character list");
            }
            markers.characters = ids.get<std::set<std::string>>();
            if (markers.characters->size() != ids.size())
            {
                throw std::runtime_error("Duplicate lock-on marker character ID");
            }
        }
    }
    if (data.contains("nameBoards"))
    {
        const auto& source = data.at("nameBoards");
        detail::CheckKeys(source, {"enabled", "styles", "defaultStyle", "characters", "distance", "scenes"});
        auto& boards = hud.nameBoards;
        boards.enabled = source.value("enabled", boards.enabled);
        boards.defaultStyle = source.value("defaultStyle", boards.defaultStyle);
        boards.characters = source.value("characters", boards.characters);
        auto distance = [](const Json& entry)
        {
            const auto pair = Pair(entry);
            return NameBoardDistance{pair.x, pair.y};
        };
        boards.distance = distance(source.at("distance"));
        if (!source.at("styles").is_object() || (source.contains("scenes") && !source.at("scenes").is_object()))
        {
            throw std::runtime_error("Invalid name board table");
        }
        if (source.contains("scenes"))
        {
            for (const auto& [id, value] : source.at("scenes").items())
            {
                boards.scenes.emplace(id, distance(value));
            }
        }
        for (const auto& [id, value] : source.at("styles").items())
        {
            detail::CheckKeys(value, {"font", "fontSize", "color", "outline", "showHp"});
            const auto& rgb = value.at("color");
            const auto& size = value.at("fontSize");
            if (!rgb.is_array() || rgb.size() != 3 || !size.is_number_integer() || size < 1 || size > 256)
            {
                throw std::runtime_error("Invalid name board style: " + id);
            }
            boards.styles.emplace(id, NameBoardStyle{value.at("font").get<std::string>(), size.get<int>(),
                Vector3(rgb[0].get<float>(), rgb[1].get<float>(), rgb[2].get<float>()),
                value.at("outline").get<bool>(), value.at("showHp").get<bool>()});
        }
    }
    if (data.contains("pauseMenu"))
    {
        hud.pauseMenu = data.at("pauseMenu");
    }
    hud.id = prototype ? data.value("id", hud.id) : Id(data);
    if (!prototype || data.contains("slots"))
    {
        hud.slots = ReadSlots(data.at("slots"));
    }
    if (prototype)
    {
        hud.ValidateSlots();
    }
    else
    {
        hud.Validate();
    }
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
    if (paths.DataRoot().empty())
    {
        throw std::runtime_error("HUD assignment requires a definition root");
    }
    HudAssignment result{paths.Source(DefinitionPaths::ScenePath(sceneID, DefinitionPaths::SceneFile::HudAssignment)),
                         sceneID, {}, paths.Source(DefinitionPaths::HUD(sceneID))};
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
    result.layoutPath = paths.Source(DefinitionPaths::HUD(result.hudID));
    result.shared = result.hudID != sceneID;
    return result;
}

void SaveHudAssignment(const DefinitionPaths& paths, const std::string& sceneID,
                       const HudAssignment& original, const std::string& hudID)
{
    if (!DefinitionPaths::ValidId(hudID))
    {
        throw std::runtime_error("Invalid HUD ID");
    }
    constexpr auto kind = DefinitionPaths::SceneFile::HudAssignment;
    const auto destination = paths.SceneDestination(DefinitionPaths::ScenePath(sceneID, kind), kind);
    if (destination.empty())
    {
        throw std::runtime_error("Invalid scene HUD destination");
    }
    const auto current = LoadHudAssignment(paths, sceneID);
    if (current.path != original.path || current.source != original.source)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before assigning.");
    }
    const auto target = paths.Source(DefinitionPaths::HUD(hudID));
    if (hudID != sceneID || std::filesystem::exists(target))
    {
        LoadHudLayout(target);
    }
    if (current.hudID != hudID)
    {
        const Json data = {{"version", 1}, {"hudID", hudID}};
        const bool saved = detail::SaveJsonFromText(destination, data, current.source);
        if (!saved)
        {
            throw std::runtime_error("Cannot save scene HUD assignment");
        }
    }
}

static HudLayoutSource ReadHudFile(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open HUD: " + file.string());
    }
    std::string source(std::istreambuf_iterator<char>(input), {});
    if (input.bad())
    {
        throw std::runtime_error("Cannot read HUD: " + file.string());
    }
    return {ParseHudLayout(source), std::move(source)};
}

HudLayoutSource ReadAssignedHud(const HudAssignment& assignment)
{
    if (!std::filesystem::exists(assignment.layoutPath))
    {
        if (assignment.shared)
        {
            throw std::runtime_error("Missing shared HUD. Assign another HUD or choose Scene Default.");
        }
        return {};
    }
    return ReadHudFile(assignment.layoutPath);
}

HudLayoutDesc LoadSceneHud(const DefinitionPaths& paths, const std::string& sceneID)
{
    return ReadAssignedHud(LoadHudAssignment(paths, sceneID)).layout;
}

HudLayoutDesc LoadHudLayout(const std::filesystem::path& file)
{
    return ReadHudFile(file).layout;
}

static Json EncodeHudLayout(const HudLayoutDesc& hud, bool prototype = false)
{
    if (prototype)
    {
        hud.ValidateSlots();
    }
    else
    {
        hud.Validate();
    }
    Json data{{"version", 1}, {"id", hud.id}, {"slots", WriteSlots(hud.slots)}};
    if (!hud.pauseMenu.empty())
    {
        data["pauseMenu"] = hud.pauseMenu;
    }
    const auto& markers = hud.lockOnMarkers;
    if (markers != HudLockOnMarkers{})
    {
        auto& target = data["lockOnMarkers"];
        target = {{"enabled", markers.enabled}, {"candidate", markers.candidate}, {"locked", markers.locked},
                  {"size", {markers.size.x, markers.size.y}}, {"groundLift", markers.groundLift},
                  {"fitToGroundPlane", markers.fitToGroundPlane}};
        if (markers.characters)
        {
            target["characters"] = *markers.characters;
        }
    }
    const auto& boards = hud.nameBoards;
    if (boards != HudNameBoards{})
    {
        auto& target = data["nameBoards"];
        target = {{"enabled", boards.enabled}, {"defaultStyle", boards.defaultStyle}, {"characters", boards.characters},
                  {"distance", {boards.distance.maxDistance, boards.distance.fadeDistance}},
                  {"styles", Json::object()}, {"scenes", Json::object()}};
        for (const auto& [id, style] : boards.styles)
        {
            target["styles"][id] = {{"font", style.font}, {"fontSize", style.fontSize},
                {"color", {style.color.x, style.color.y, style.color.z}},
                {"outline", style.outline}, {"showHp", style.showHp}};
        }
        for (const auto& [id, value] : boards.scenes)
        {
            target["scenes"][id] = {value.maxDistance, value.fadeDistance};
        }
    }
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

void SaveHudLayout(const DefinitionPaths& paths, const HudLayoutDesc& hud, const std::string& original)
{
    const auto file = paths.HudDestination(hud.id);
    if (file.empty())
    {
        throw std::runtime_error("Invalid HUD destination");
    }
    const auto data = EncodeHudLayout(hud);
    for (const auto& image : {hud.lockOnMarkers.candidate, hud.lockOnMarkers.locked})
    {
        if (!image.empty())
        {
            auto* surface = IMG_Load(paths.Resolve(image).string().c_str());
            if (!surface)
            {
                throw std::runtime_error("Cannot load lock-on marker: " + image);
            }
            SDL_DestroySurface(surface);
        }
    }
    if (!hud.nameBoards.styles.empty())
    {
        // Application を起動しない保存経路でも利用できるよう、今回の初期化分だけ解放する。
        if (!TTF_Init())
        {
            throw std::runtime_error(std::string("Cannot initialize SDL_ttf: ") + SDL_GetError());
        }
        struct FontSession
        {
            ~FontSession() { TTF_Quit(); }
        } session;

        // プレビューのキャッシュを使わず、保存時点のファイルを実行時と同じサイズで開く。
        for (const auto& [id, style] : hud.nameBoards.styles)
        {
            const auto path = paths.Resolve(style.font);
            toy::TextFont font;
            if (!std::filesystem::is_regular_file(path) || !font.Load(path.string(), style.fontSize))
            {
                throw std::runtime_error("Cannot load name board font [" + id + "]: " + style.font);
            }
        }
    }
    if (!hud.pauseMenu.empty())
    {
        const auto menu = ReadMenu(paths, hud.pauseMenu);
        if (menu.dynamic)
        {
            throw std::runtime_error("Pause menu requires static actions");
        }
        ValidateMenuTree(ResolveMenus(paths, menu), ProjectEvents(paths));
    }
    for (const auto& slot : hud.slots)
    {
        if (slot.menu)
        {
            ValidateMenuTree(ResolveMenus(paths, ReadMenu(paths, slot.menu->id)), ProjectEvents(paths));
        }
    }
    const bool saved = detail::SaveJsonFromText(file, data, original);
    if (!saved)
    {
        throw std::runtime_error("Cannot save HUD. Check for external changes and reload.");
    }
}

} // namespace toy::kit
