#include "KitStudio/AssetReferences.h"
#include "Entry.h"
#include "Editor.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <map>

namespace studio::assets {
using Gui = toy::kit::gear::ImGuiSystem;
using Launch = toy::launcher::AssetLaunch;

static Tool Create(toy::Application& app, const Key& key)
{
    if (key.folder == "Objects") return MakeObject(app, key);
    if (key.folder == "Particles") return MakeParticle(app, key);
    if (key.folder == "Projectiles") return MakeProjectile(app, key);
    if (key.folder == "Characters") return MakeCharacter(app, key);
    if (key.folder == "Terrain") return MakeTerrain(app, key);
    throw std::runtime_error("Unknown asset type: " + key.folder);
}

struct AssetDesigner::Workspace
{
    AssetDesigner& app;
    std::vector<fs::path> games = FindGames();
    std::map<std::string, std::vector<std::string>> files;
    std::map<Key, Tool> documents;
    std::vector<Key> back, forward;
    Key current;
    std::optional<Key> pending;
    unsigned serial = 0;
    std::string filter, error;
    bool closing = false, discard = false, reveal = false;
    Gui::PanelHandle panel;

    explicit Workspace(AssetDesigner& owner) : app(owner)
    {
        auto launch = std::exchange(Launch::Current(), {});
        if (!launch.game.empty() && std::find(games.begin(), games.end(), launch.game) == games.end())
            games.push_back(launch.game);
        current.game = launch.game.empty() && !games.empty() ? games.front() : launch.game;
        Refresh();
        if (!launch.logical.empty()) Select({current.game, Folder(launch.logical), launch.logical});
        panel = Gui::Get(app)->RegisterPanel([this] { Draw(); });
    }

    Editor* Active() const
    {
        auto it = documents.find(current);
        return it == documents.end() ? nullptr : it->second.get();
    }

    void Refresh()
    {
        files.clear();
        if (current.game.empty()) return;
        Project project{current.game};
        for (auto folder : folders)
        {
            auto& list = files[folder];
            for (auto& file : project.Paths().Files(folder, {".json"}))
                if (Folder(file) == folder) list.push_back(file);
        }
    }

    void Select(Key next)
    {
        if (next == current) return;
        if (Active()) back.push_back(current);
        forward.clear();
        pending = next;
    }

    void Move(std::vector<Key>& from, std::vector<Key>& to)
    {
        if (from.empty()) return;
        if (Active()) to.push_back(current);
        pending = from.back();
        from.pop_back();
    }

    void Switch(Key next)
    {
        error.clear();
        app.GetRenderer()->WaitIdle();
        if (auto* old = Active()) old->Suspend();
        if (current.game != next.game)
        {
            app.GetAssetManager()->UnloadData(toy::Mount::Assets);
            app.GetAssetManager()->UnloadData(toy::kit::GearPaths::Root);
        }
        current = next;
        Refresh();
        reveal = true;
        filter.clear();
        if (next.folder.empty()) return;
        Project{next.game}.Mount(*app.GetAssetManager());
        if (auto* found = Active()) found->Resume();
        else
        {
            auto editor = Create(app, next);
            editor->openParticle = [this](const std::string& id) {
                try
                {
                    const Project project{current.game};
                    const toy::kit::DefinitionFiles particles(project.Paths(), toy::kit::GearPaths::Particles);
                    Select({current.game, "Particles", particles.Require(id)});
                }
                catch (const std::exception& e) { error = id + ": " + e.what(); }
            };
            documents.emplace(next, std::move(editor));
        }
    }

    void Update(float dt)
    {
        try
        {
            if (pending) Switch(*std::exchange(pending, {}));
            if (auto* active = Active())
            {
                active->Tick(dt);
                auto file = active->File();
                if (file == current.logical || (!current.temporary && file.empty() && !error.empty())) return;
                Key next{current.game, current.folder, file, file.empty() ? ++serial : 0};
                if (documents.contains(next))
                {
                    if (documents.at(next)->Dirty()) { error = "Asset already open with edits"; return; }
                    documents.erase(next);
                }
                auto node = documents.extract(current);
                node.key() = next;
                documents.insert(std::move(node));
                for (auto* stack : {&back, &forward})
                    for (auto& key : *stack)
                        if (key == current && key.temporary) key = next;
                current = next;
                Refresh();
                reveal = true;
            }
        }
        catch (const std::exception& e) { error = e.what(); }
    }

    void Row(const Key& key)
    {
        auto name = key.temporary ? "New #" + std::to_string(key.temporary) :
            Utf8(key.logical.lexically_relative(toy::kit::GearPaths::Folder(key.folder.c_str())));
        if (!filter.empty() && name.find(filter) == std::string::npos) return;
        if (documents.contains(key) && documents.at(key)->Dirty()) name += " *";
        if (ImGui::Selectable(name.c_str(), key == current)) Select(key);
        if (reveal && key == current) ImGui::SetScrollHereY();
    }

    void Draw()
    {
        if (Gui::Get(app)->IsEditorHidden()) return;
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({Sidebar(), ImGui::GetIO().DisplaySize.y});
        if (ImGui::Begin("Assets", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_HorizontalScrollbar))
        {
            if (ImGui::Button("<")) Move(back, forward);
            ImGui::SameLine();
            if (ImGui::Button(">")) Move(forward, back);
            ImGui::SameLine();
            if (ImGui::Button("Refresh")) { games = FindGames(); Refresh(); }
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##game", Utf8(current.game.filename()).c_str()))
            {
                for (auto& game : games)
                    if (ImGui::Selectable(Utf8(game).c_str(), game == current.game) && game != current.game)
                        Select({game});
                ImGui::EndCombo();
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##search", "Search", &filter);
            if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
            if (auto* active = Active()) active->Commands();
            for (auto& [folder, list] : files)
            {
                if ((reveal && current.folder == folder) || !filter.empty()) ImGui::SetNextItemOpen(true);
                bool open = ImGui::TreeNode(folder.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton(("+##" + folder).c_str())) Select({current.game, folder, {}, ++serial});
                if (!open) continue;
                for (auto& [key, tool] : documents)
                    if (key.game == current.game && key.folder == folder && key.temporary) Row(key);
                for (auto& file : list) Row({current.game, folder, file});
                ImGui::TreePop();
            }
            reveal = false;
            if (closing) ImGui::OpenPopup("Unsaved assets");
            if (ImGui::BeginPopupModal("Unsaved assets", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                for (auto& [key, doc] : documents)
                    if (doc->Dirty())
                    {
                        auto label = Utf8(key.game.filename()) + "/" + key.folder + "/" +
                            (key.temporary ? std::to_string(key.temporary) : Utf8(key.logical.filename()));
                        if (ImGui::Selectable(label.c_str())) { Select(key); closing = false; }
                    }
                if (ImGui::Button("Discard all and exit"))
                {
                    discard = true;
                    SDL_Event event{};
                    event.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&event);
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) { closing = false; ImGui::CloseCurrentPopup(); }
                ImGui::EndPopup();
            }
        }
        ImGui::End();
    }
};

AssetDesigner::AssetDesigner() = default;
AssetDesigner::~AssetDesigner() = default;
void AssetDesigner::InitGame() { workspace = std::make_unique<Workspace>(*this); }
void AssetDesigner::UpdateGame(float dt) { workspace->Update(dt); }
void AssetDesigner::ProcessInput(const toy::InputState& input)
{
    if (workspace && workspace->Active()) workspace->Active()->Input(input);
}
toy::SimulationMode AssetDesigner::GetSimulationMode() const
{
    return workspace && workspace->Active() ? workspace->Active()->Mode() : toy::SimulationMode::Running;
}
bool AssetDesigner::CanClose()
{
    if (!workspace || workspace->discard) return true;
    for (auto& [key, doc] : workspace->documents)
        if (doc->Dirty()) { workspace->closing = true; return false; }
    return true;
}
void AssetDesigner::ShutdownGame() { workspace.reset(); }
}
