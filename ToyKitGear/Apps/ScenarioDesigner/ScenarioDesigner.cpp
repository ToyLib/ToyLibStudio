#include "Launcher/AssetLaunch.h"
#include "Entry.h"
#include "Document.h"
#include "PhaseEditor.h"
#include "Common/Project.h"
#include "GearUI/ImGuiSystem.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace scenario_designer {
using studio::Utf8;

namespace {
std::string& String(Json& item, const char* key)
{
    return item.at(key).get_ref<std::string&>();
}

void OptionalText(Json& item, const char* key, const char* label)
{
    auto value = item.value(key, "");
    if (ImGui::InputText(label, &value))
    {
        if (value.empty())
        {
            item.erase(key);
        }
        else
        {
            item[key] = value;
        }
    }
}

std::string Destination(const Json& route)
{
    if (route.contains("next"))
    {
        return " > " + route.value("next", "");
    }
    if (route.contains("signal"))
    {
        return " ! " + route.value("signal", "");
    }
    return Tr(" / End");
}
} // namespace

struct ScenarioDesigner::Workspace
{
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    std::vector<fs::path> games = studio::FindGames();
    fs::path game, scenarioDirectory;
    std::vector<Entry> entries;
    Document doc;
    PhaseEditor phases;
    bool phaseMode = false;
    CameraOptions cameras;
    EnvironmentOptions environments;
    std::string status, rename, filter;
    bool error = false;
    int selected = 0;
    std::vector<ImVec2> positions;
    ImVec2 pan{24, 24};
    float zoom = 1;
    std::function<void()> pending;

    explicit Workspace(ScenarioDesigner& app)
    {
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
        if (!games.empty())
        {
            Try([&] {
                auto& launch = toy::launcher::AssetLaunch::Current();
                if (!launch.game.empty())
                {
                    Switch(launch.game, studio::Project{launch.game}.Paths().Resolve(launch.logical));
                    launch = {};
                    return;
                }
                auto it = std::find_if(games.begin(), games.end(), [](const auto& path) {
                    return fs::is_directory(studio::Project{path}.Scenarios());
                });
                Switch(it == games.end() ? games.front() : *it);
            });
        }
    }

    void Try(const std::function<void()>& action)
    {
        status.clear();
        error = false;
        try
        {
            action();
        }
        catch (const std::exception& e)
        {
            error = true;
            status = e.what();
        }
    }

    void Request(std::function<void()> action, bool changeGame = false)
    {
        if ((phaseMode ? phases.draft.Dirty() : doc.Dirty()) || (changeGame && (doc.Dirty() || phases.draft.Dirty())))
        {
            pending = std::move(action);
        }
        else
        {
            Try(action);
        }
    }

    Json& Nodes() { return doc.data.at("nodes"); }

    void Select(int index)
    {
        selected = index;
        rename = String(Nodes()[index], "id");
    }

    float Height(int index)
    {
        auto& node = Nodes()[index];
        return 98.f + 26.f * (node.contains("choices") ? node["choices"].size() : 1);
    }

    void Arrange()
    {
        positions.assign(Nodes().size(), {-1, -1});
        std::vector<int> level{doc.Find(String(doc.data, "start"))};
        std::vector<bool> seen(Nodes().size());
        seen[level.front()] = true;
        float y = 0;
        while (!level.empty())
        {
            std::vector<int> next;
            float x = 0, height = 0;
            for (int i : level)
            {
                positions[i] = {x, y};
                x += 326;
                height = std::max(height, Height(i));
                auto enqueue = [&](Json& route) {
                    if (!route.contains("next"))
                    {
                        return;
                    }
                    int target = doc.Find(String(route, "next"));
                    if (target < 0 || seen[target])
                    {
                        return;
                    }
                    seen[target] = true;
                    next.push_back(target);
                };
                auto& node = Nodes()[i];
                if (node.contains("choices"))
                {
                    for (auto& choice : node["choices"])
                    {
                        enqueue(choice);
                    }
                }
                else
                {
                    enqueue(node);
                }
            }
            y += height + 42;
            level = std::move(next);
        }
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            if (!seen[i])
            {
                positions[i] = {0, y};
                y += Height(i) + 42;
            }
        }
        pan = {24, 24};
        zoom = 1;
    }

    void Open(const fs::path& path)
    {
        doc.Open(path);
        Select(doc.Find(String(doc.data, "start")));
        Arrange();
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            if (!node.contains("editorPos"))
            {
                continue;
            }
            const auto& pos = node["editorPos"];
            if (pos.is_array() && pos.size() == 2 && pos[0].is_number() && pos[1].is_number())
            {
                positions[i] = {pos[0].get<float>(), pos[1].get<float>()};
            }
        }
        Focus();
    }

    void Focus()
    {
        pan = {24 - positions[selected].x * zoom, 24 - positions[selected].y * zoom};
    }

    void Switch(fs::path path, fs::path prefer = {})
    {
        auto directory = studio::Project{path}.Scenarios();
        auto list = Scan(directory);
        cameras = CameraOptions::Scan(path);
        environments = ScanEnvironments(path);
        game = std::move(path);
        scenarioDirectory = std::move(directory);
        entries = std::move(list);
        doc = {};
        phases = {};
        phases.ScanScenes(studio::Project{game}.Paths().Directory(toy::kit::GearPaths::Scenes));
        phaseMode = prefer.filename() == "Phases.json";
        if (phaseMode)
        {
            phases.Open(prefer.parent_path());
        }
        filter.clear();
        auto valid = std::find_if(entries.begin(), entries.end(), [](const auto& e) { return e.error.empty(); });
        for (auto& e : entries)
        {
            if (e.file == prefer)
            {
                if (!e.error.empty())
                {
                    throw std::runtime_error(e.error);
                }
                Open(e.file);
                return;
            }
        }
        if (valid != entries.end())
        {
            Open(valid->file);
        }
    }

    void Save()
    {
        Try([&] {
            if (String(Nodes()[selected], "id") != rename)
            {
                doc.Rename(selected, rename);
            }
            const bool creating = doc.baseline.is_null();
            doc.Save();
            if (creating)
            {
                entries = Scan(doc.file.parent_path());
            }
            status = Tr("Saved  ") + Utf8(doc.file.filename());
        });
    }

    void Browser()
    {
        ImGui::TextDisabled("%s", Tr("GAME"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##game", Utf8(game.filename()).c_str()))
        {
            for (auto& path : games)
            {
                if (ImGui::Selectable(Utf8(path.filename()).c_str(), path == game) && path != game)
                {
                    Request([this, path, showPhases = phaseMode] {
                        Switch(path);
                        if (showPhases)
                        {
                            ShowPhases();
                        }
                    }, true);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::Spacing();
        if (phaseMode)
        {
            ImGui::TextDisabled("%s",Tr("Scenes"));
            fs::path target;
            for (const auto& scene : phases.scenes)
            {
                const auto file = scene / "Phases.json";
                const auto title = Utf8(scene.filename()) + (fs::exists(file) ? "" : "   +");
                if (ImGui::Selectable(title.c_str(), phases.draft.file == file) && phases.draft.file != file)
                {
                    target = scene;
                }
            }
            if (!target.empty())
            {
                Request([this, target] { phases.Open(target); });
            }
            ImGui::Spacing();
            ImGui::TextWrapped("%s",Tr("Select a scene to edit Phases.json."));
            return;
        }
        ImGui::TextDisabled(Tr("EVENTS  /  %d"), static_cast<int>(entries.size()));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", Tr("Find event ID"), &filter);
        for (auto& entry : entries)
        {
            const auto label = entry.id.empty() ? Utf8(entry.file.filename()) : entry.id;
            if (label.find(filter) == std::string::npos)
            {
                continue;
            }
            ImGui::PushID(&entry);
            ImGui::BeginDisabled(!entry.error.empty());
            if (ImGui::Selectable(label.c_str(), entry.file == doc.file) && entry.file != doc.file)
            {
                Request([this, path = entry.file] { Open(path); });
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::SetTooltip("%s", Utf8(entry.file).c_str());
            }
            if (!entry.error.empty())
            {
                ImGui::TextWrapped("%s", entry.error.c_str());
            }
            ImGui::PopID();
        }
        if (!doc.file.empty() && doc.baseline.is_null())
        {
            ImGui::TextColored({.4f,.9f,.75f,1}, "%s  *", String(doc.data, "eventID").c_str());
        }
        else if (entries.empty())
        {
            ImGui::TextWrapped("%s", Tr("No scenario JSON files found."));
        }
        if (doc.file.empty())
        {
            return;
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("NODES"));
        for (int i = 0; i < static_cast<int>(Nodes().size()); ++i)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(String(Nodes()[i], "id").c_str(), selected == i))
            {
                Select(i);
                Focus();
            }
            ImGui::PopID();
        }
    }

    void Route(Json& route)
    {
        bool signal = route.contains("signal");
        const auto label = signal ? "Signal" : route.value("next", "End");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##route", label.c_str()))
        {
            if (ImGui::Selectable(Label("End"), !signal && !route.contains("next")))
            {
                route.erase("signal");
                route.erase("next");
            }
            if (ImGui::Selectable(Label("Signal"), signal))
            {
                route.erase("next");
                if (!signal)
                {
                    route["signal"] = "";
                }
            }
            for (auto& node : Nodes())
            {
                auto& id = String(node, "id");
                if (ImGui::Selectable(("> " + id).c_str(), route.value("next", "") == id))
                {
                    route.erase("signal");
                    route["next"] = id;
                }
            }
            ImGui::EndCombo();
        }
        if (route.contains("signal"))
        {
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##signal", Tr("Signal ID"), &String(route, "signal"));
        }
    }

    void Environment(Json& node)
    {
        ImGui::SeparatorText(Tr("ENVIRONMENT"));
        const auto id = node.contains("environment") ? node.at("environment").value("id", "") : "";
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##environment", id.empty() ? Tr("Keep current") : id.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Try([&] { environments = ScanEnvironments(game); });
            }
            if (ImGui::Selectable(Label("Keep current"), id.empty()))
            {
                node.erase("environment");
            }
            if (ImGui::Selectable(Label("Default"), id == "Default"))
            {
                node["environment"]["id"] = "Default";
            }
            for (const auto& [preset, scenes] : environments)
            {
                std::string label = preset + "   /   ";
                for (const auto& scene : scenes)
                {
                    if (scene != scenes.front())
                    {
                        label += ", ";
                    }
                    label += scene;
                }
                if (ImGui::Selectable(label.c_str(), id == preset))
                {
                    node["environment"]["id"] = preset;
                }
            }
            if (environments.empty())
            {
                ImGui::TextWrapped("%s", Tr("Add with F10 → Environment → + Preset."));
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", Tr("Loads the chosen environment from the running scene when this line starts."));
        if (!id.empty() && id != "Default" && !environments.contains(id))
        {
            ImGui::TextWrapped("%s", Tr("The environment was not found."));
        }
    }

    // 会話シーンで使うカメラの位置や注視先を編集し、ショットの見え方を調整する。
    void Camera(Json& node)
    {
        ImGui::Separator();
        bool enabled = node.contains("camera");
        if (ImGui::Checkbox(Label("Camera"), &enabled))
        {
            if (enabled)
            {
                node["camera"] = {{"position", ""}, {"lookAt", {{"actor", ""}}}, {"duration", 0.f}};
            }
            else
            {
                node.erase("camera");
            }
        }
        ImGui::SetItemTooltip("%s", Tr("Lines with this off keep the previous shot."));
        if (!enabled)
        {
            return;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh markers")))
        {
            Try([&] { cameras = CameraOptions::Scan(game); });
        }

        auto& camera = node.at("camera");
        auto& look = camera.at("lookAt");
        auto& position = String(camera, "position");
        const auto actor = look.value("actor", "");
        ImGui::TextDisabled("%s", Tr("POSITION  /  Scene Marker"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##position", position.empty() ? Tr("Scene Marker...") : position.c_str()))
        {
            for (const auto& [scene, ids] : cameras.scenes)
            {
                ImGui::SeparatorText(scene.c_str());
                ImGui::PushID(scene.c_str());
                for (const auto& id : ids)
                {
                    if (ImGui::Selectable(id.c_str(), position == id))
                    {
                        position = id;
                    }
                }
                ImGui::PopID();
            }
            if (cameras.scenes.empty())
            {
                ImGui::TextDisabled("%s", Tr("No scene markers"));
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("%s", Tr("LOOK AT  /  Actor"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##actor", actor.empty() ? Tr("Look at actor...") : actor.c_str()))
        {
            for (const auto& [id, data] : cameras.actors)
            {
                if (ImGui::Selectable((id + "  /  " + data.name).c_str(), id == actor) && id != actor)
                {
                    cameras.ChangeActor(look, id);
                }
            }
            ImGui::EndCombo();
        }
        const auto it = cameras.actors.find(String(look, "actor"));
        ImGui::TextDisabled("%s", Tr("TARGET  /  Character Marker"));
        const auto marker = look.value("marker", "");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##characterMarker", marker.empty() ? Tr("No Character Marker") : marker.c_str()))
        {
            if (ImGui::Selectable(Label("No Character Marker"), marker.empty()))
            {
                look.erase("marker");
            }
            if (it != cameras.actors.end())
            {
                for (const auto& id : it->second.markers)
                {
                    if (ImGui::Selectable(id.c_str(), marker == id))
                    {
                        look["marker"] = id;
                    }
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::TreeNode(Label("Manual IDs")))
        {
            ImGui::InputText(Label("Position"), &position);
            ImGui::InputText(Label("Actor"), &String(look, "actor"));
            OptionalText(look, "marker", Label("Marker"));
            ImGui::TreePop();
        }
        if (position.empty() || String(look, "actor").empty())
        {
            ImGui::TextWrapped("%s", Tr("Select a camera position and an actor."));
        }
        else if (!std::ranges::any_of(cameras.scenes, [&](const auto& pair) {
                     return std::ranges::find(pair.second, position) != pair.second.end(); }))
        {
            ImGui::TextWrapped("%s", Tr("The camera position is not in the list."));
        }
        else if (it == cameras.actors.end())
        {
            ImGui::TextWrapped("%s", Tr("The actor ID is not in the character list."));
        }
        else if (!marker.empty() && std::ranges::find(it->second.markers, marker) == it->second.markers.end())
        {
            ImGui::TextWrapped("%s", Tr("This character has no such marker."));
        }

        float duration = camera.value("duration", 0.f);
        if (ImGui::DragFloat(Label("Seconds"), &duration, .01f, 0, 0, "%.2f") && std::isfinite(duration))
        {
            camera["duration"] = std::max(0.f, duration);
        }
        ImGui::SetItemTooltip("%s", Tr("0 s cuts instantly. A positive value blends."));
        bool offset = look.contains("offset");
        if (ImGui::Checkbox(Label("Offset"), &offset))
        {
            if (offset)
            {
                look["offset"] = {0.f, 0.f, 0.f};
            }
            else
            {
                look.erase("offset");
            }
        }
        if (offset)
        {
            auto values = look.at("offset").get<std::array<float, 3>>();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::DragFloat3("##offset", values.data(), .01f, 0, 0, "%.3f") &&
                std::ranges::all_of(values, [](float v) { return std::isfinite(v); }))
            {
                look["offset"] = values;
            }
        }
        ImGui::Separator();
    }

    void Inspector()
    {
        auto& node = Nodes()[selected];
        ImGui::PushID(selected);
        ImGui::TextDisabled("%s", Tr("NODE ID"));
        ImGui::SetNextItemWidth(-85);
        ImGui::InputText("##rename", &rename);
        ImGui::SameLine();
        if (ImGui::Button(Label("Rename")))
        {
            Try([&] { doc.Rename(selected, rename); });
        }
        if (doc.data["start"] == node["id"])
        {
            ImGui::TextColored({.4f,.9f,.72f,1}, "%s", Tr("Start node"));
        }
        else if (ImGui::Button(Label("Set as start")))
        {
            doc.data["start"] = node["id"];
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("SPEAKER  /  blank for narration"));
        ImGui::SetNextItemWidth(-1);
        OptionalText(node, "speaker", "##speaker");
        ImGui::TextDisabled("%s", Tr("TEXT"));
        ImGui::InputTextMultiline("##text", &String(node, "text"), {-1, ImGui::GetTextLineHeight() * 6});
        Environment(node);
        Camera(node);
        if (!node.contains("choices"))
        {
            ImGui::TextDisabled("%s", Tr("NEXT"));
            Route(node);
        }
        else
        {
            auto& choices = node["choices"];
            int remove = -1, up = -1;
            for (int i = 0; i < static_cast<int>(choices.size()); ++i)
            {
                ImGui::PushID(i);
                ImGui::Separator();
                ImGui::TextDisabled(Tr("CHOICE %d"), i+1);
                ImGui::SameLine();
                if (ImGui::RadioButton(Label("Default"), node.value("defaultChoice", 0) == i))
                {
                    node["defaultChoice"] = i;
                }
                ImGui::SameLine();
                if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
                {
                    remove = i;
                }
                if (i > 0)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(Label("Up")))
                    {
                        up = i;
                    }
                }
                ImGui::SetNextItemWidth(-1);
                ImGui::InputText("##choice", &String(choices[i], "text"));
                Route(choices[i]);
                ImGui::PopID();
            }
            if (up > 0)
            {
                doc.MoveChoiceUp(selected, up);
            }
            if (remove >= 0)
            {
                doc.RemoveChoice(selected, remove);
            }
        }
        if (ImGui::Button(Label("+ Choice")))
        {
            doc.AddChoice(selected);
        }
        ImGui::Spacing();
        ImGui::Separator();
        if (toy::kit::gear::editor::DangerButton(Label("Delete node")))
        {
            ImGui::OpenPopup(Label("Delete?"));
        }
        if (ImGui::BeginPopup(Label("Delete?")))
        {
            if (ImGui::Button(Label("Confirm delete")))
            {
                Try([&] {
                    doc.Remove(selected);
                    positions.erase(positions.begin() + selected);
                    Select(doc.Find(String(doc.data, "start")));
                });
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }

    int drag = -1;
    int socket = -1;

    void StorePositions()
    {
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            Nodes()[i]["editorPos"] = {positions[i].x, positions[i].y};
        }
    }

    void Canvas()
    {
        const auto origin = ImGui::GetCursorScreenPos();
        auto size = ImGui::GetContentRegionAvail();
        if (size.x < 1 || size.y < 1)
        {
            return;
        }
        ImGui::InvisibleButton("graph", size);
        const auto& io = ImGui::GetIO();
        const auto mouse = io.MousePos;
        auto point = [&](float x, float y) {
            return ImVec2(origin.x + pan.x + x * zoom, origin.y + pan.y + y * zoom);
        };
        constexpr float width = 280;
        if (ImGui::IsItemHovered() && io.MouseWheel != 0)
        {
            const float old = zoom;
            zoom = std::clamp(old * std::pow(1.12f, io.MouseWheel), .45f, 1.65f);
            pan.x += (mouse.x - origin.x - pan.x) * (1 - zoom / old);
            pan.y += (mouse.y - origin.y - pan.y) * (1 - zoom / old);
        }
        auto hitNode = [&] {
            for (int i = static_cast<int>(positions.size()) - 1; i >= 0; --i)
            {
                const auto p = point(positions[i].x, positions[i].y);
                if (mouse.x >= p.x && mouse.x < p.x + width * zoom &&
                    mouse.y >= p.y && mouse.y < p.y + Height(i) * zoom)
                {
                    return i;
                }
            }
            return -1;
        };
        auto port = [&](int index, int row) {
            return point(positions[index].x + width, positions[index].y + 105 + row * 26);
        };
        if (ImGui::IsItemActivated())
        {
            drag = hitNode();
            socket = -1;
            for (int i = static_cast<int>(positions.size()) - 1; i >= 0 && socket < 0; --i)
            {
                const auto& node = Nodes()[i];
                int rows = node.contains("choices") ? static_cast<int>(node["choices"].size()) : 1;
                for (int n = 0; n < rows; ++n)
                {
                    auto p = port(i,n);
                    if (std::abs(mouse.x - p.x) <= 9 && std::abs(mouse.y - p.y) <= 9)
                    {
                        drag = i;
                        socket = n;
                        break;
                    }
                }
            }
            if (drag >= 0)
            {
                Select(drag);
            }
        }
        if (socket >= 0 && ImGui::IsItemDeactivated())
        {
            const int target = hitNode();
            if (target >= 0 && io.MouseDragMaxDistanceSqr[0] > 36.f)
            {
                auto& node = Nodes()[drag];
                auto& route = node.contains("choices") ? node["choices"][socket] : node;
                route.erase("signal");
                route["next"] = Nodes()[target]["id"];
            }
            socket = -1;
        }
        if (socket < 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
        {
            if (drag < 0)
            {
                pan.x += io.MouseDelta.x;
                pan.y += io.MouseDelta.y;
            }
            else
            {
                auto& p = positions[drag];
                p.x += io.MouseDelta.x / zoom;
                p.y += io.MouseDelta.y / zoom;
                Nodes()[drag]["editorPos"] = {p.x,p.y};
            }
        }

        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, {origin.x+size.x, origin.y+size.y}, true);
        draw->AddRectFilled(origin, {origin.x+size.x, origin.y+size.y}, IM_COL32(18,24,33,255));
        const float step = 28 * zoom;
        for (float x = std::fmod(pan.x, step); x < size.x; x += step)
        {
            for (float y = std::fmod(pan.y, step); y < size.y; y += step)
            {
                draw->AddCircleFilled({origin.x+x,origin.y+y}, 1, IM_COL32(54,67,82,255), 4);
            }
        }
        constexpr auto mint = IM_COL32(103,226,192,255);
        constexpr auto blue = IM_COL32(123,181,250,255);
        constexpr auto gold = IM_COL32(255,199,112,255);
        constexpr auto white = IM_COL32(234,241,251,255);
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            const auto p = positions[i];
            auto link = [&](Json& route, int row) {
                if (!route.contains("next"))
                {
                    return;
                }
                int target = doc.Find(String(route, "next"));
                if (target < 0)
                {
                    return;
                }
                auto q = positions[target];
                auto a = point(p.x+width, p.y+105+row*26);
                auto b = point(q.x+width, q.y+16);
                auto color = i == selected || target == selected ? mint : blue;
                float bend = (42 + 18*row) * zoom;
                draw->AddBezierCubic(a, {a.x+bend,a.y}, {b.x+bend,b.y}, b, color, 2);
                draw->AddTriangleFilled(b, {b.x+9,b.y-5}, {b.x+9,b.y+5}, color);
            };
            if (node.contains("choices"))
            {
                int row = 0;
                for (auto& choice : node["choices"])
                {
                    link(choice, row++);
                }
            }
            else
            {
                link(node, 0);
            }
        }
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            const auto p = positions[i];
            auto at = [&](float x, float y){ return point(p.x+x,p.y+y); };
            const auto a = at(0,0), b = at(width,Height(i));
            if (b.x < origin.x || a.x > origin.x+size.x || b.y < origin.y || a.y > origin.y+size.y)
            {
                continue;
            }
            const bool start = node["id"] == doc.data["start"];
            draw->AddRectFilled(a,b,IM_COL32(35,46,60,255),7);
            draw->AddRect(a,b,i == selected ? mint : IM_COL32(75,95,118,255),7.f,2.f);
            auto text = [&](float y, ImU32 color, const std::string& value) {
                draw->PushClipRect(at(10,y),at(width-10,y+21),true);
                draw->AddText(ImGui::GetFont(),16*zoom,at(12,y),color,value.c_str());
                if (socket >= 0 && ImGui::IsItemActive())
                {
                    const auto a = port(drag,socket);
                    draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
                }
                draw->PopClipRect();
            };
            text(8,start ? mint : blue,(start ? Tr("START   ") : "") + String(node,"id") +
                    (node.contains("environment") ? "   /   " + String(node.at("environment"), "id") : ""));
            text(34,white,node.value("speaker",Tr("Narration")) +
                    (node.contains("camera") ? "   /   " + node.at("camera").value("position", "") : ""));
            text(59,IM_COL32(188,202,220,255),String(node,"text"));
            draw->AddLine(at(10,85),at(width-10,85),IM_COL32(67,84,106,255));
            auto row = [&](Json& route, int n, const std::string& title) {
                auto color = route.contains("signal") ? gold : blue;
                text(96+26*n,color,title + Destination(route));
                draw->AddCircleFilled(at(width,105+26*n),4*zoom,color);
            };
            if (node.contains("choices"))
            {
                int n = 0;
                for (auto& c : node["choices"])
                {
                    row(c,n++,String(c,"text"));
                }
            }
            else
            {
                row(node,0,"");
            }
        }
        if (socket >= 0 && ImGui::IsItemActive())
        {
            const auto a = port(drag,socket);
            draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
        }
        draw->PopClipRect();
    }

    std::string eventID, createError;
    Preview preview;
    bool fromSelection = false;
    bool resetScroll = false;

    void NewEvent()
    {
        ImGui::BeginDisabled(game.empty());
        if (ImGui::Button(Label("New Event")))
        {
            eventID.clear();
            createError.clear();
            ImGui::OpenPopup(Label("New Event"));
        }
        ImGui::EndDisabled();
        ImGui::SetNextWindowSize({430, 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(Label("New Event"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::TextDisabled("%s", Utf8(scenarioDirectory.lexically_relative(game.parent_path())).c_str());
        ImGui::TextUnformatted(Tr("Event ID"));
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputTextWithHint("##newID", "VillageTalk", &eventID, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextWrapped(Tr("Save writes %s.json after you enter the first line."), eventID.empty() ? "<ID>" : eventID.c_str());
        if (!createError.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,.55f,.42f,1));
            ImGui::TextWrapped("%s", createError.c_str());
            ImGui::PopStyleColor();
        }
        if (ImGui::Button(Label("Create")) || enter)
        {
            try
            {
                Document draft;
                draft.New(scenarioDirectory, eventID);
                Request([this, draft = std::move(draft)]() mutable {
                    doc = std::move(draft);
                    filter.clear();
                    Select(0);
                    Arrange();
                    status = Tr("New draft  /  Enter text and save to create the event.");
                });
                ImGui::CloseCurrentPopup();
            }
            catch (const std::exception& e)
            {
                createError = e.what();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // 会話のプレビューを進め、選択肢や台詞の切り替えを実際の流れに沿って確認する。
    void PreviewDialog()
    {
        if (ImGui::Button(Label("Preview")))
        {
            Try([&] {
                preview.Start(doc.data, fromSelection ? String(Nodes()[selected], "id") : "");
                resetScroll = true;
                ImGui::OpenPopup(Label("Dialogue Preview"));
            });
        }
        ImGui::SameLine();
        ImGui::Checkbox(Label("From node"), &fromSelection);
        const auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize({std::min(740.f, size.x*.9f), std::min(510.f, size.y*.9f)});
        if (!ImGui::BeginPopupModal(Label("Dialogue Preview"), nullptr, ImGuiWindowFlags_NoResize))
        {
            return;
        }
        ImGui::TextColored({.4f,.9f,.75f,1}, "%s   /   %s", String(doc.data,"eventID").c_str(), preview.Node().c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Tr("  Preview only"));
        ImGui::Separator();

        const float footer = ImGui::GetFrameHeightWithSpacing() * 1.4f;
        ImGui::BeginChild("Dialogue", {0, -footer});
        const bool enteringNode = resetScroll;
        if (resetScroll)
        {
            ImGui::SetScrollY(0);
            resetScroll = false;
        }
        if (preview.Finished())
        {
            ImGui::TextDisabled("%s", Tr("END"));
            if (preview.Signal().empty())
            {
                ImGui::TextUnformatted(Tr("Conversation finished."));
            }
            else
            {
                ImGui::TextColored({1,.8f,.44f,1}, Tr("Signal  /  %s"), preview.Signal().c_str());
            }
        }
        else
        {
            const auto& line = preview.Line();
            ImGui::Spacing();
            ImGui::TextWrapped("%s", line.Message().c_str());
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            if (line.choices.empty())
            {
                if (ImGui::Button(Label("Next"), {140,0}) || ImGui::IsKeyPressed(ImGuiKey_Enter, false))
                {
                    preview.Advance();
                    resetScroll = true;
                }
            }
            else
            {
                for (size_t i = 0; i < line.choices.size(); ++i)
                {
                    ImGui::PushID(static_cast<int>(i));
                    const bool initial = static_cast<int>(i) == line.defaultChoice;
                    const auto label = std::to_string(i + 1) + ".  " + line.choices[i] + (initial ? Tr("  [Default]") : "");
                    const float wrap = std::max(1.f, ImGui::GetContentRegionAvail().x - 24);
                    const float height = ImGui::CalcTextSize(label.c_str(), nullptr, false, wrap).y + 16;
                    const auto pos = ImGui::GetCursorScreenPos();
                    if (enteringNode && initial)
                    {
                        ImGui::SetKeyboardFocusHere();
                    }
                    bool picked = ImGui::Button("##pick", {-1,height});
                    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                        {pos.x+12,pos.y+8}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str(), nullptr, wrap);
                    ImGui::PopID();
                    if (picked)
                    {
                        preview.Advance(i);
                        resetScroll = true;
                        break;
                    }
                }
            }
        }
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::BeginDisabled(!preview.CanBack());
        if (ImGui::Button(Label("Back")))
        {
            preview.Back();
            resetScroll = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Restart")))
        {
            preview.Restart();
            resetScroll = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Edit node")))
        {
            Select(doc.Find(preview.Node()));
            Focus();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // シナリオの選択と各項目の編集をまとめ、現在の下書きからプレビューを操作する。
    void ShowPhases()
    {
        phaseMode = true;
        status.clear();
        if (!phases.draft.file.empty())
        {
            return;
        }
        Try([this] {
            for (const auto& scene : phases.scenes)
            {
                if (fs::exists(scene / "Phases.json"))
                {
                    phases.Open(scene);
                    break;
                }
            }
        });
    }

    void PhaseToolbar()
    {
        if (phases.draft.file.empty())
        {
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Reload")))
        {
            Request([this] { phases.Open(phases.draft.file.parent_path()); });
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")) || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S,false)))
        {
            Try([&] {
                phases.draft.Save(Scan(scenarioDirectory));
                status = Tr("Saved  ") + Utf8(phases.draft.file);
            });
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Graph"),!phases.matrix)) phases.matrix = false;
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Spawn matrix"),phases.matrix)) phases.matrix = true;
        ImGui::SameLine();
        if (ImGui::Button(Label("+ Phase")))
        {
            phases.Add();
        }
        ImGui::SameLine();
        ImGui::Text("%s  /  %s%s",Utf8(phases.draft.file.parent_path().filename()).c_str(),
                    phases.selected.c_str(), phases.draft.Dirty() ? "  *" : "");
    }

    void EventToolbar()
    {
        ImGui::SameLine();
        NewEvent();
        ImGui::SameLine();
        if (ImGui::Button(Label("Reload")) && !game.empty())
        {
            Request([this] {
                entries = Scan(scenarioDirectory);
                cameras = CameraOptions::Scan(game);
                environments = ScanEnvironments(game);
                if (!doc.file.empty() && fs::exists(doc.file)) Open(doc.file);
                else doc = {};
            });
        }
        if (!doc.file.empty())
        {
            ImGui::SameLine();
            if (ImGui::Button(Label("Save")) || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S,false)))
            {
                Save();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("+ Node")))
            {
                auto p = positions[selected];
                p.x += 326;
                for (int i = 0; i < static_cast<int>(positions.size()); ++i)
                {
                    if (std::abs(positions[i].x - p.x) < 300)
                    {
                        p.y = std::max(p.y, positions[i].y + Height(i) + 42);
                    }
                }
                Select(doc.Add());
                positions.push_back(p);
                StorePositions();
                Focus();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Arrange")))
            {
                Arrange();
                for (auto& node : Nodes())
                {
                    node.erase("editorPos");
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Focus")))
            {
                Focus();
            }
            ImGui::SameLine();
            PreviewDialog();
            ImGui::SameLine();
            ImGui::Text("%s%s",String(doc.data,"eventID").c_str(),doc.Dirty() ? "  *" : "");
        }
    }

    void Draw()
    {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Scenario Designer", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({.4f,.9f,.75f,1}, "%s", Tr("SCENARIO DESIGNER"));
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Events"),!phaseMode))
        {
            phaseMode = false;
            status.clear();
        }
        ImGui::SameLine();
        if (doc.Dirty() && phaseMode)
        {
            ImGui::TextUnformatted("*");
            ImGui::SameLine();
        }
        if (ImGui::RadioButton(Label("Phases"),phaseMode))
        {
            ShowPhases();
        }
        if (phases.draft.Dirty() && !phaseMode)
        {
            ImGui::SameLine();
            ImGui::TextUnformatted("*");
        }
        if (phaseMode)
        {
            PhaseToolbar();
        }
        else
        {
            EventToolbar();
        }
        if (status.empty())
        {
            ImGui::TextDisabled("%s", phaseMode ? Tr("Select a phase to edit its transitions and events.") : Tr("Drag a dot to connect  /  Drag background to pan  /  Wheel to zoom"));
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Text,error ? ImVec4(1,.55f,.42f,1) : ImVec4(.4f,.9f,.75f,1));
            ImGui::TextWrapped("%s",status.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        const float available = ImGui::GetContentRegionAvail().x;
        const float right = std::min(375.f, available * .34f);
        ImGui::BeginChild("Events",{std::min(215.f,available*.2f),0},true);
        Browser();
        ImGui::EndChild();
        if (phaseMode && phases.matrix && !phases.draft.file.empty())
        {
            ImGui::SameLine();
            ImGui::BeginChild("MatrixPanel",{0,0},true);
            phases.Matrix();
            ImGui::EndChild();
        }
        else if (phaseMode && !phases.draft.file.empty())
        {
            ImGui::SameLine();
            ImGui::BeginChild("PhaseGraph",{-right-ImGui::GetStyle().ItemSpacing.x,0},true,ImGuiWindowFlags_HorizontalScrollbar);
            phases.Graph();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("PhaseInspector",{0,0},true);
            phases.Inspector(entries);
            ImGui::EndChild();
            if (!phases.openEvent.empty())
            {
                const auto id = std::exchange(phases.openEvent,{});
                for (const auto& entry : entries)
                {
                    if (entry.id == id && entry.error.empty())
                    {
                        phaseMode = false;
                        if (entry.file != doc.file)
                        {
                            Request([this, path = entry.file] { Open(path); });
                        }
                        break;
                    }
                }
            }
        }
        else if (!phaseMode && !doc.file.empty())
        {
            ImGui::SameLine();
            ImGui::BeginChild("Canvas",{-right-ImGui::GetStyle().ItemSpacing.x,0},false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            Canvas();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Inspector",{0,0},true);
            Inspector();
            ImGui::EndChild();
        }
        if (pending)
        {
            ImGui::OpenPopup(Label("Unsaved changes"));
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved edits?"));
            if (ImGui::Button(Label("Discard")))
            {
                auto action = std::exchange(pending, {});
                Try(action);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                pending = {};
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }
};

ScenarioDesigner::ScenarioDesigner() = default;
ScenarioDesigner::~ScenarioDesigner() = default;
void ScenarioDesigner::InitGame() { mWorkspace = std::make_unique<Workspace>(*this); }
void ScenarioDesigner::UpdateGame(float) {}
void ScenarioDesigner::ShutdownGame() { mWorkspace.reset(); }
} // namespace scenario_designer
