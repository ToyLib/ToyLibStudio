#include "Common/Project.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "Entry.h"
#include "Editor.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <map>

namespace studio::assets {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;
using Gui = toy::kit::gear::ImGuiSystem;
using Launch = toy::launcher::AssetLaunch;

static Tool Create(toy::Application& app, const Key& key, const Project& project)
{
    if (key.folder == "Items")
    {
        return MakeItem(app, project);
    }
    if (key.folder == "Objects")
    {
        return MakeObject(app, project);
    }
    if (key.folder == "Particles")
    {
        return MakeParticle(app, project);
    }
    if (key.folder == "Projectiles")
    {
        return MakeProjectile(app, project);
    }
    if (key.folder == "Characters")
    {
        return MakeCharacter(app, project);
    }
    if (key.folder == "Terrain")
    {
        return MakeTerrain(app, project);
    }
    throw std::runtime_error("Unknown asset type: " + key.folder);
}

struct AssetDesigner::Workspace
{
    AssetDesigner& app;
    Projects projects;
    std::vector<fs::path> games{projects.FindGames()};
    std::map<std::string, std::vector<std::string>> files;
    std::map<Key, Tool> documents;
    std::vector<Key> back, forward;
    Key current;
    enum class Action { Select, Back, Forward, Reload, Close };
    struct Request { Key key; Action action; };
    std::optional<Request> pending;
    Editor* live{};
    bool changedDocument{};
    unsigned serial{};
    std::string filter, error;
    bool closing{}, discard{}, reveal{};
    Gui::PanelHandle panel;

    explicit Workspace(AssetDesigner& owner) : app(owner)
    {
        DefaultLighting(app);
        auto launch = std::exchange(Launch::Current(), {});
        if (!launch.game.empty() && std::find(games.begin(), games.end(), launch.game) == games.end())
        {
            games.push_back(launch.game);
        }
        current.game = launch.game.empty() && !games.empty() ? games.front() : launch.game;
        Refresh();
        if (!Folder(launch.logical).empty())
        {
            Select({current.game, Folder(launch.logical), launch.logical});
        }
        panel = Gui::Get(app)->RegisterPanel([this] { Draw(); });
    }

    Editor* Active() const { return live; }

    void Refresh()
    {
        files.clear();
        if (current.game.empty())
        {
            return;
        }
        const auto& project = projects.Get(current.game);
        for (auto folder : folders)
        {
            auto& list = files[folder];
            for (const auto& file : toy::kit::assets::Definitions(project.Paths(), folder))
            {
                list.push_back(file);
            }
        }
    }

    void Select(Key next)
    {
        if (next == current && Active())
        {
            return;
        }
        pending = Request{next, Action::Select};
    }

    void Move(Action action)
    {
        const auto& stack = action == Action::Back ? back : forward;
        if (!stack.empty())
        {
            pending = Request{stack.back(), action};
        }
    }

    void Mount(const Key& key, bool unload)
    {
        if (unload)
        {
            app.GetAssetManager()->UnloadData(toy::Mount::Assets);
            app.GetAssetManager()->UnloadData(toy::kit::DefinitionPaths::Root);
        }
        if (!key.folder.empty())
        {
            projects.Get(key.game).Mount(*app.GetAssetManager());
        }
    }

    void Switch(Request request)
    {
        auto& [next, action] = request;
        error.clear();
        if (!next.folder.empty())
        {
            std::error_code ec;
            if (!projects.Get(next.game).Paths().EnsureDirectories(ec))
            {
                throw std::runtime_error(ec.message());
            }
        }
        const bool changeGame = current.game != next.game;
        app.GetRenderer()->WaitIdle();
        auto* old = std::exchange(live, nullptr);
        if (old)
        {
            old->Suspend();
        }
        Tool editor;
        Editor* candidate = nullptr;
        try
        {
            Mount(next, changeGame);
            if (!next.folder.empty())
            {
                if (action != Action::Reload && documents.contains(next))
                {
                    candidate = documents.at(next).get();
                    candidate->Resume();
                    candidate->previewChanged = false;
                }
                else
                {
                    editor = Create(app, next, projects.Get(next.game));
                    candidate = editor.get();
                    candidate->Start(next);
                }
            }
        }
        catch (...)
        {
            if (candidate)
            {
                candidate->Suspend();
            }
            Mount(current, changeGame);
            if (old)
            {
                try { old->Resume(); live = old; }
                catch (...) { old->Suspend(); throw; }
            }
            throw;
        }

        // Commit navigation only once the replacement preview is ready.
        if (action == Action::Close)
        {
            documents.erase(current);
            std::erase(back, current);
            std::erase(forward, current);
        }
        else if (action != Action::Reload)
        {
            if (action == Action::Back)
            {
                back.pop_back();
            }
            if (action == Action::Forward)
            {
                forward.pop_back();
            }
            if (action == Action::Select)
            {
                forward.clear();
            }
            if (old)
            {
                (action == Action::Back ? forward : back).push_back(current);
            }
        }
        if (editor)
        {
            editor->beforeSave = [this](const fs::path& file) {
                const auto& project = projects.Get(current.game);
                for (const auto& [key, doc] : documents)
                {
                    if (key == current || key.game != current.game || key.logical.empty())
                    {
                        continue;
                    }
                    const auto other = project.Paths().Resolve(key.logical);
                    std::error_code ec;
                    if (other.lexically_normal() == file.lexically_normal() || fs::equivalent(file, other, ec))
                    {
                        throw std::runtime_error("Close the destination document first: " + Utf8(key.logical));
                    }
                }
            };
            editor->scriptSaved = [this](const std::string& name, const std::string& source) {
                for (auto& [key, doc] : documents)
                {
                    if (key.game == current.game && doc.get() != live)
                    {
                        doc->ScriptSaved(name, source);
                    }
                }
            };
            editor->documentChanged = [this] { changedDocument = true; };
            editor->openParticle = [this](const std::string& id) {
                try
                {
                    const auto& project = projects.Get(current.game);
                    const toy::kit::DefinitionFiles particles(project.Paths(), toy::kit::DefinitionPaths::Particles);
                    Select({current.game, "Particles", particles.Require(id)});
                }
                catch (const std::exception& e) { error = id + ": " + e.what(); }
            };
            documents.insert_or_assign(next, std::move(editor));
        }
        current = next;
        live = candidate;
        Refresh();
        reveal = true;
        filter.clear();
        if (Gui::Get(app)->IsEditorHidden())
        {
            Gui::Get(app)->ToggleEditorOverlay();
        }
    }

    // Editors report successful writes and new drafts. Rekey outside ImGui callbacks.
    void CommitDocument()
    {
        const auto file = live->File();
        if (!file.empty() && current.folder == "Particles")
        {
            const auto id = Utf8(file.stem());
            for (auto& [key, doc] : documents)
            {
                if (key.game == current.game && doc->UsesParticle(id))
                {
                    doc->previewChanged = true;
                }
            }
        }
        if (file == current.logical)
        {
            return;
        }
        Key next{current.game, current.folder, file, file.empty() ? ++serial : 0};
        auto node = documents.extract(current);
        node.key() = next;
        documents.insert(std::move(node));
        if (current.temporary)
        {
            for (auto* stack : {&back, &forward})
            {
                std::replace(stack->begin(), stack->end(), current, next);
            }
            if (pending && pending->key == current)
            {
                pending->key = next;
            }
        }
        current = next;
        live->ResetHistory();
        Refresh();
        reveal = true;
    }

    void Update(float dt)
    {
        try
        {
            if (std::exchange(changedDocument, false))
            {
                CommitDocument();
            }
            if (pending)
            {
                Switch(*std::exchange(pending, {}));
            }
            if (live)
            {
                live->Tick(dt);
            }
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
    }

    void Row(const Key& key)
    {
        auto name = key.temporary ? std::string(Tr("New")) + " #" + std::to_string(key.temporary) :
            Utf8(key.logical.lexically_relative(toy::kit::DefinitionPaths::Folder(key.folder.c_str())));
        if (!filter.empty() && name.find(filter) == std::string::npos)
        {
            return;
        }
        if (auto it = documents.find(key); it != documents.end())
        {
            if (it->second->Dirty())
            {
                name += " *";
            }
            if (it->second->previewChanged)
            {
                name += "  ↻";
            }
        }
        if (ImGui::Selectable(name.c_str(), key == current))
        {
            Select(key);
        }
        if (reveal && key == current)
        {
            ImGui::SetScrollHereY();
        }
    }

    void DocumentActions(Editor& editor)
    {
        editor.Commands();
        ImGui::BeginDisabled(current.logical.empty());
        if (ImGui::Button(Label("Reload")))
        {
            if (!app.ReloadActive())
            {
                ImGui::OpenPopup(Label("Discard and reload?"));
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Close")))
        {
            if (!app.CloseActive())
            {
                ImGui::OpenPopup(Label("Discard and close?"));
            }
        }
        for (bool reload : {true, false})
        {
            if (ImGui::BeginPopupModal(Label(reload ? "Discard and reload?" : "Discard and close?"),
                                       nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextWrapped("%s", Tr("Cancel to save in the inspector."));
                if (ImGui::Button(Label("Discard")))
                {
                    if (reload)
                    {
                        app.ReloadActive(Changes::Discard);
                    }
                    else
                    {
                        app.CloseActive(Changes::Discard);
                    }
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(Label("Cancel")))
                {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    }

    void Draw()
    {
        if (Gui::Get(app)->IsEditorHidden() && !closing && Active())
        {
            return;
        }
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({Sidebar(), ImGui::GetIO().DisplaySize.y});
        if (ImGui::Begin("Assets", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_HorizontalScrollbar))
        {
            if (ImGui::Button("<"))
            {
                app.Back();
            }
            ImGui::SameLine();
            if (ImGui::Button(">"))
            {
                app.Forward();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Refresh")))
            {
                games = projects.FindGames();
                Refresh();
            }
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##game", Utf8(current.game.filename()).c_str()))
            {
                for (auto& game : games)
                {
                    if (ImGui::Selectable(Utf8(game).c_str(), game == current.game) && game != current.game)
                    {
                        Select({game});
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##search", Tr("Search"), &filter);
            if (!error.empty())
            {
                ImGui::TextWrapped("%s", error.c_str());
            }
            if (auto* active = Active())
            {
                DocumentActions(*active);
            }
            for (auto& [folder, list] : files)
            {
                if ((reveal && current.folder == folder) || !filter.empty())
                {
                    ImGui::SetNextItemOpen(true);
                }
                bool open = ImGui::TreeNode(Label(folder.c_str()));
                ImGui::SameLine();
                if (ImGui::SmallButton(("+##" + folder).c_str()))
                {
                    app.NewAsset(folder);
                }
                if (!open)
                {
                    continue;
                }
                for (auto& [key, tool] : documents)
                {
                    if (key.game == current.game && key.folder == folder && key.temporary)
                    {
                        Row(key);
                    }
                }
                for (auto& file : list)
                {
                    Row({current.game, folder, file});
                }
                ImGui::TreePop();
            }
            reveal = false;
            if (closing)
            {
                ImGui::OpenPopup(Label("Unsaved assets"));
            }
            if (ImGui::BeginPopupModal(Label("Unsaved assets"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextWrapped("%s", Tr("Select an asset to review and save it."));
                ImGui::BeginChild("UnsavedList", {ImGui::GetFontSize()*25, ImGui::GetFontSize()*8},
                                  0, ImGuiWindowFlags_HorizontalScrollbar);
                for (auto& [key, doc] : documents)
                {
                    if (doc->Dirty())
                    {
                        auto label = Utf8(key.game.filename()) + "/" +
                            (key.temporary ? key.folder + " #" + std::to_string(key.temporary) : Utf8(key.logical));
                        if (ImGui::Selectable(label.c_str()))
                        {
                            Select(key);
                            closing = false;
                            if (Gui::Get(app)->IsEditorHidden())
                            {
                                Gui::Get(app)->ToggleEditorOverlay();
                            }
                            ImGui::CloseCurrentPopup();
                        }
                    }
                }
                ImGui::EndChild();
                if (ImGui::Button(Label("Discard all and exit")))
                {
                    SDL_Event event{};
                    event.type = SDL_EVENT_QUIT;
                    discard = SDL_PushEvent(&event);
                }
                ImGui::SameLine();
                if (ImGui::Button(Label("Cancel")))
                {
                    closing = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        ImGui::End();
    }
};

AssetDesigner::AssetDesigner() = default;
AssetDesigner::~AssetDesigner() = default;
void AssetDesigner::InitGame() { workspace = std::make_unique<Workspace>(*this); }
void AssetDesigner::Open(const fs::path& game, const fs::path& logical)
{
    auto folder = Folder(logical);
    if (!folder.empty())
    {
        workspace->Select({game, folder, logical});
    }
}
void AssetDesigner::NewAsset(std::string_view folder)
{
    if (!workspace->current.game.empty() && std::ranges::find(folders, folder) != std::end(folders))
    {
        workspace->Select({workspace->current.game, std::string(folder), {}, ++workspace->serial});
    }
}

void AssetDesigner::Forward() { workspace->Move(Workspace::Action::Forward); }

bool AssetDesigner::CloseActive(Changes policy)
{
    auto* editor = workspace->Active();
    if (!editor || (policy == Changes::Protect && editor->Dirty()))
    {
        return false;
    }
    workspace->pending = Workspace::Request{Key{workspace->current.game}, Workspace::Action::Close};
    return true;
}

bool AssetDesigner::ReloadActive(Changes policy)
{
    auto* editor = workspace->Active();
    if (!editor || workspace->current.logical.empty() || (policy == Changes::Protect && editor->Dirty()))
    {
        return false;
    }
    workspace->pending = Workspace::Request{workspace->current, Workspace::Action::Reload};
    return true;
}

fs::path AssetDesigner::ActiveGame() const { return workspace->current.game; }
bool AssetDesigner::HasUnsavedChanges() const
{
    return workspace && std::ranges::any_of(workspace->documents, [](const auto& item) {
        return item.second->Dirty();
    });
}

void AssetDesigner::Back() { workspace->Move(Workspace::Action::Back); }
fs::path AssetDesigner::ActiveFile() const
{
    return workspace->Active() ? workspace->Active()->File() : fs::path{};
}
void AssetDesigner::UpdateGame(float dt) { workspace->Update(dt); }
void AssetDesigner::ProcessInput(const toy::InputState& input)
{
    if (workspace && workspace->Active())
    {
        workspace->Active()->Input(input);
    }
}
toy::SimulationMode AssetDesigner::GetSimulationMode() const
{
    return workspace && workspace->Active() ? workspace->Active()->Mode() : toy::SimulationMode::Running;
}
bool AssetDesigner::CanClose()
{
    if (!workspace || workspace->discard)
    {
        return true;
    }
    workspace->closing = HasUnsavedChanges();
    return !workspace->closing;
}
void AssetDesigner::ShutdownGame() { workspace.reset(); }
}
