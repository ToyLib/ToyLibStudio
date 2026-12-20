#include "HudEditor.h"
#include "KitStudio/StudioPaths.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <stdexcept>

namespace toy::kit::gear {

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
std::string Read(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error("Cannot read HUD file");
    }
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

// 親を変えても元のスロットに付いていた独自フィールドを ID で引き継ぐ。
void IndexSlots(const Json& slots, std::map<std::string, Json>& index)
{
    for (const auto& item : slots)
    {
        auto& copy = index[item.at("id").get<std::string>()];
        copy = item;
        copy.erase("children");
        if (item.contains("children"))
        {
            IndexSlots(item.at("children"), index);
        }
    }
}

void MergeSlots(Json& edited, const std::map<std::string, Json>& index)
{
    for (auto& item : edited)
    {
        const auto old = index.find(item.at("id").get<std::string>());
        if (old != index.end())
        {
            auto target = old->second;
            auto& layout = target.at("layout");
            for (auto key : {"anchor", "pivot", "offset", "size", "stretch", "stretchMargin"})
            {
                layout.erase(key);
            }
            // Kit が既定値を省略しても、以前の指定が残らないようにする。
            for (auto key : {"texture", "captureId", "capturePreset", "drawOrder", "showBackground",
                             "showBorder", "textOffset", "label"})
            {
                target.erase(key);
            }
            auto clearStyle = [&](const char* name, std::initializer_list<const char*> keys) {
                if (!item.contains(name))
                {
                    target.erase(name);
                }
                else if (target.contains(name))
                {
                    for (auto key : keys)
                    {
                        target[name].erase(key);
                    }
                }
            };
            clearStyle("widget", {"color", "alpha", "font", "fontSize", "text"});
            clearStyle("nineSlice", {"enabled", "border", "cornerScale"});
            clearStyle("padding", {"topLeft", "bottomRight"});
            target.merge_patch(item);
            item = std::move(target);
        }
        if (item.contains("children"))
        {
            MergeSlots(item["children"], index);
        }
    }
}

} // namespace

HudEditor::HudEditor(const fs::path& assets, const std::string& sceneID)
    : assetRoot(assets)
{
    if (!StudioPaths::ValidId(sceneID))
    {
        status = "A valid scene ID is required.";
        failed = true;
        return;
    }
    scene = sceneID;
    Reload();
}

std::vector<std::string> HudEditor::AvailableHuds() const
{
    std::vector<std::string> ids;
    std::error_code ec;
    for (fs::directory_iterator it(StudioPaths(assetRoot).Resolve(StudioPaths::Folder(StudioPaths::HUDs)), ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        const auto id = path.stem().string();
        if (path.extension() == ".json" && id != scene && StudioPaths::ValidId(id) && it->is_regular_file(ec))
        {
            ids.push_back(id);
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void HudEditor::Assign(const std::string& hudID)
{
    if (dirty)
    {
        throw std::runtime_error("Save or reload HUD before assigning.");
    }
    if (!StudioPaths::ValidId(hudID))
    {
        throw std::runtime_error("Invalid HUD ID");
    }
    auto current = LoadHudAssignment(assetRoot, scene);
    if (current.source != assignment.source)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before assigning.");
    }
    const auto target = StudioPaths(assetRoot).Resolve(StudioPaths::HUD(hudID));
    if (hudID != scene || fs::exists(target))
    {
        LoadHudLayout(target);
    }
    if (current.hudID != hudID)
    {
        auto data = current.source.empty() ? Json{{"version", 1}} : Json::parse(current.source);
        data["hudID"] = hudID;
        const bool saved = current.source.empty() ? JsonHelper::CreateNewFile(current.path, data)
                                                  : JsonHelper::ReplaceWithBackup(current.path, data);
        if (!saved)
        {
            throw std::runtime_error("Cannot save scene HUD assignment");
        }
    }
    Reload();
}

void HudEditor::Reload()
{
    try
    {
        RefreshTextures();
        // 読み込み失敗時に現在の編集内容が消えないよう、割り当てとレイアウトを揃えてから入れ替える。
        auto nextAssignment = LoadHudAssignment(assetRoot, scene);
        auto nextFile = StudioPaths(assetRoot).Resolve(StudioPaths::HUD(nextAssignment.hudID));
        const bool exists = fs::exists(nextFile);
        if (!ready)
        {
            assignment = nextAssignment;
            candidate = assignment.hudID;
        }
        if (!exists && nextAssignment.hudID != scene)
        {
            throw std::runtime_error("Missing shared HUD. Assign another HUD or choose Scene Default.");
        }
        auto source = exists ? Read(nextFile) : std::string{};
        HudLayoutDesc next;
        if (exists)
        {
            next = ParseHudLayout(source);
        }
        else
        {
            next.id = scene;
        }
        assignment = std::move(nextAssignment);
        candidate = assignment.hudID;
        file = std::move(nextFile);
        hud = std::move(next);
        original = std::move(source);
        selected.clear();
        drag.reset();
        dirty = failed = false;
        ready = previewPending = true;
        status = original.empty() ? "Add a slot to create this HUD." : "";
    }
    catch (const std::exception& e)
    {
        failed = true;
        status = e.what();
    }
}

void HudEditor::Save()
{
    if (!ready)
    {
        throw std::runtime_error("No HUD loaded");
    }
    if (LoadHudAssignment(assetRoot, scene).source != assignment.source)
    {
        throw std::runtime_error("Scene HUD changed on disk. Reload before saving.");
    }
    auto data = Json::parse(HudLayoutJson(hud));
    if (original.empty())
    {
        if (!JsonHelper::CreateNewFile(file, data))
        {
            throw std::runtime_error("Cannot create HUD file");
        }
    }
    else
    {
        if (Read(file) != original)
        {
            throw std::runtime_error("HUD changed on disk. Reload before saving.");
        }
        auto merged = Json::parse(original);
        std::map<std::string, Json> index;
        IndexSlots(merged.at("slots"), index);
        MergeSlots(data.at("slots"), index);
        merged["slots"] = std::move(data.at("slots"));
        ParseHudLayout(merged.dump());
        if (!JsonHelper::ReplaceWithBackup(file, merged))
        {
            throw std::runtime_error("HUD backup or save failed");
        }
    }
    original = Read(file);
    dirty = failed = false;
    status = "HUD saved.";
}

} // namespace toy::kit::gear
