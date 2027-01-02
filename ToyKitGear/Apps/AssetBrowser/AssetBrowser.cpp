#include "ModelPreview.h"
#include "GearUI/Theme.h"
#include "Entry.h"
#include "Thumbnails.h"
#include "CharacterDesigner/Project.h"
#include "GearUI/ImGuiSystem.h"
#include "Launcher/AssetLaunch.h"
#include "Engine/Core/ApplicationEntry.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Render/LightingManager.h"
#include "Audio/AudioSystem.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <future>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Items;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace game_entry::AssetBrowser {
using namespace studio::assets;
using studio::Utf8;
using toy::launcher::AssetLaunch;
namespace fs = std::filesystem;

static void SDLCALL FileChosen(void* data, const char* const* paths, int)
{
    std::unique_ptr<std::promise<std::string>> reply(static_cast<std::promise<std::string>*>(data));
    if (!paths)
    {
        reply->set_exception(std::make_exception_ptr(std::runtime_error(SDL_GetError())));
    }
    else
    {
        reply->set_value(*paths ? *paths : "");
    }
}

static void Reveal(const Path& folder)
{
    std::string url = "file://";
    if (folder.has_root_name())
    {
        url += "/";
    }
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : Utf8(folder))
    {
        if (std::isalnum(c) || std::string_view("/:-._~").find(c) != std::string_view::npos)
        {
            url += char(c);
        }
        else
        {
            url += '%';
            url += hex[c/16];
            url += hex[c%16];
        }
    }
    if (!SDL_OpenURL(url.c_str()))
    {
        throw std::runtime_error(SDL_GetError());
    }
}

struct Application::Workspace
{
    Application& app;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    toy::SoundComponent* audio;
    ModelPreview model;
    Thumbnails images;
    studio::Projects projects;
    std::vector<Path> games{projects.FindGames()};
    std::unique_ptr<Library> library;
    Path folder, target, selected, importSource;
    Kind kind{Kind::Folder};
    std::string query, status, name, action;
    int filter{};
    bool refresh{}, popup{}, failed{}, expand{};
    std::future<std::string> dialog;

    explicit Workspace(Application& owner) : app(owner)
    {
        auto actor = app.GetActorManager()->Create<toy::Actor>();
        audio = actor->CreateComponent<toy::SoundComponent>();
        model.Initialize(*actor);
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }

    template<class F> bool Try(F fn)
    {
        failed = false;
        status.clear();
        try
        {
            fn();
            return true;
        }
        catch (const std::exception& e)
        {
            status = e.what();
            failed = true;
            return false;
        }
    }

    void Stop()
    {
        audio->Stop();
        app.GetAudioSystem()->StopMusic(toy::MusicLayer::Preview);
        model.Stop();
    }

    void Navigate(Path path)
    {
        Stop();
        folder = std::move(path);
        if (library->Writable(folder))
        {
            target = folder;
        }
        selected.clear();
        filter = 0;
        query.clear();
        expand = true;
    }

    void OpenGame(const Path& game)
    {
        auto next = std::make_unique<Library>(projects.Get(game));
        app.GetRenderer()->WaitIdle();
        Stop();
        model.Release();
        next->project.Mount(*app.GetAssetManager());
        library = std::move(next);
        images.Clear();
        Navigate(library->root);
    }

    void Update()
    {
        if (refresh)
        {
            refresh = false;
            Try([&] {
                Stop();
                app.GetRenderer()->WaitIdle();
                model.Release();
                for (auto mount : {toy::Mount::Definitions, toy::Mount::Assets, toy::Mount::ToyKit})
                {
                    app.GetAssetManager()->UnloadData(mount);
                }
                library->Refresh();
                images.Clear();
                if (!fs::is_directory(folder))
                {
                    Navigate(library->root);
                }
                if (!fs::is_directory(target))
                {
                    target = library->root;
                }
                if (!selected.empty() && !fs::exists(selected))
                {
                    selected.clear();
                }
            });
        }
        if (dialog.valid() && dialog.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            Try([&] {
                auto text = dialog.get();
                if (text.empty())
                {
                    return;
                }
                importSource = Path(std::u8string(text.begin(),text.end()));
                Ask("Import",Utf8(importSource.filename()));
            });
        }
    }

    // ファイルの種類を判定し、対応するプレビューに必要なアセットを読み込む。
    void Open()
    {
        if (kind == Kind::Folder)
        {
            Navigate(selected);
            return;
        }
        Stop();
        auto logical = library->Logical(selected);
        if (logical.empty())
        {
            throw std::runtime_error(Tr("File is outside the configured asset folders."));
        }
        auto tool = library->Designer(selected);
        if (!tool.empty())
        {
            AssetLaunch::Current() = {library->project.game,logical};
            toy::GetLaunchOptions().nextGame = tool;
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            if (!SDL_PushEvent(&quit))
            {
                toy::GetLaunchOptions().nextGame.clear();
                AssetLaunch::Current() = {};
                throw std::runtime_error(SDL_GetError());
            }
            return;
        }
        auto* assets = app.GetAssetManager();
        auto [mount,path] = assets->SplitPath(Utf8(logical));
        if (kind == Kind::Audio)
        {
            if (Lower(Utf8(selected.extension())) == ".ogg")
            {
                if (!app.GetAudioSystem()->PlayMusic(toy::MusicLayer::Preview,mount,path))
                {
                    throw std::runtime_error(Tr("Cannot play OGG."));
                }
            }
            else
            {
                audio->SetSound(mount,path);
                audio->Play();
                if (!audio->IsPlaying())
                {
                    throw std::runtime_error(Tr("Cannot play WAV."));
                }
            }
        }
        else if (kind == Kind::Model)
        {
            auto asset = assets->GetMesh(mount,path);
            model.Show(asset);
        }
        else if (kind == Kind::Image)
        {
            largeImage = true;
        }
        else
        {
            Reveal(selected.parent_path());
        }
    }

    bool largeImage{};
    void Ask(std::string operation, std::string initial = {})
    {
        action = std::move(operation);
        name = std::move(initial);
        popup = true;
        failed = false;
        status.clear();
    }

    void Apply()
    {
        Stop();
        Path result;
        if (action == "Delete")
        {
            library->Remove(selected);
        }
        else if (action == "Rename")
        {
            result = library->Rename(selected,name);
        }
        else
        {
            Path source;
            if (action == "Import")
            {
                source = importSource;
            }
            if (action == "Duplicate" || action == "Copy to Project")
            {
                source = selected;
            }
            auto dest = action == "Duplicate" ? selected.parent_path() : target;
            result = library->Create(dest,name,source);
        }
        Navigate(result.empty() ? folder : result.parent_path());
        refresh = true;
    }

    void Confirmation()
    {
        if (popup)
        {
            ImGui::OpenPopup(Label("File operation"));
            popup = false;
        }
        if (!ImGui::BeginPopupModal(Label("File operation"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::TextUnformatted(action.c_str());
        bool deleting = action == "Delete";
        auto dir = deleting || action == "Rename" || action == "Duplicate" ? selected.parent_path() : target;
        ImGui::TextDisabled("%s",Utf8(dir).c_str());
        if (deleting)
        {
            ImGui::Text(Tr("Permanently delete %s?"),Utf8(selected.filename()).c_str());
        }
        else
        {
            ImGui::SetNextItemWidth(380);
            ImGui::InputText(Label("Name"),&name);
        }
        if (deleting || action == "Rename" || action == "Duplicate")
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(),"%s", Tr("References, IDs and companion files are not updated."));
        }
        if (deleting)
        {
            ImGui::TextDisabled("%s", Tr("Only files and empty folders can be deleted."));
        }
        if (failed)
        {
            ImGui::TextColored(toy::kit::gear::theme::Error(),"%s",status.c_str());
        }
        if (ImGui::Button(Label("Cancel"),{125,0}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(action.c_str(),{165,0}) && Try([&] { Apply(); }))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void Tree(const Path& dir, const std::string& label)
    {
        auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (dir == folder)
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }
        if (expand && folder.lexically_relative(dir).generic_string().find("..") != 0)
        {
            ImGui::SetNextItemOpen(true);
        }
        bool open = ImGui::TreeNodeEx(Utf8(dir).c_str(),flags,"%s",label.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        {
            Navigate(dir);
        }
        if (open)
        {
            for (const auto& item : library->entries)
            {
                if (item.kind != Kind::Folder)
                {
                    break;
                }
                if (item.file.parent_path() == dir)
                {
                    Tree(item.file,item.name);
                }
            }
            ImGui::TreePop();
        }
    }

    void Grid()
    {
        ImGui::SetNextItemWidth(std::max(90.f,ImGui::GetContentRegionAvail().x-130));
        ImGui::InputTextWithHint("##search",Tr("Search this folder and subfolders"),&query);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##type",&filter,Items("All types\0Folder\0Image\0Model\0Audio\0JSON\0Other\0"));
        std::vector<const Item*> items;
        const auto term = Lower(query);
        for (const auto& item : library->entries)
        {
            if (filter && int(item.kind)+1 != filter)
            {
                continue;
            }
            if (item.search.find(term) == std::string::npos)
            {
                continue;
            }
            if (filter || !term.empty())
            {
                auto rel = item.file.lexically_relative(folder);
                if (rel.empty() || *rel.begin() == ".." || rel == ".")
                {
                    continue;
                }
            }
            else if (item.file.parent_path() != folder)
            {
                continue;
            }
            items.push_back(&item);
        }
        ImGui::TextDisabled(Tr("Items: %zu"),items.size());
        ImGui::BeginChild("Tiles");
        const int columns = std::max(1,int(ImGui::GetContentRegionAvail().x / 128));
        const float width = std::max(48.f,ImGui::GetContentRegionAvail().x / columns - ImGui::GetStyle().ItemSpacing.x);
        ImGuiListClipper clip;
        clip.Begin(int(items.size()+columns-1)/columns,122+ImGui::GetStyle().ItemSpacing.y);
        while (clip.Step())
        {
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r)
            {
                for (int i = r*columns; i < (r+1)*columns && i < int(items.size()); ++i)
                {
                    const auto& item = *items[i];
                    if (i%columns)
                    {
                        ImGui::SameLine();
                    }
                    ImGui::PushID(i);
                    auto pos = ImGui::GetCursorScreenPos();
                    ImGui::InvisibleButton("tile",{width,122});
                    bool hovered = ImGui::IsItemHovered();
                    if (hovered)
                    {
                        ImGui::SetTooltip("%s",Utf8(library->Logical(item.file)).c_str());
                    }
                    if (ImGui::IsItemClicked())
                    {
                        Stop();
                        selected = item.file;
                        kind = item.kind;
                        status.clear();
                        if (ImGui::IsMouseDoubleClicked(0))
                        {
                            Try([&] { Open(); });
                        }
                    }
                    auto draw = ImGui::GetWindowDrawList();
                    ImVec2 end{pos.x+width,pos.y+122};
                    draw->AddRectFilled(pos,end,ImGui::GetColorU32(selected == item.file ? ImGuiCol_HeaderActive :
                hovered ? ImGuiCol_HeaderHovered
                                                                                                                             : ImGuiCol_FrameBg),
                                        6);
                    if (item.kind != Kind::Image || !images.Draw(item.file,{pos.x+6,pos.y+5},{width-12,82}))
                    {
                        auto label = Labels[int(item.kind)];
                        auto tint = item.kind == Kind::Folder ? IM_COL32(255,201,109,255) : IM_COL32(147,208,255,255);
                        draw->AddText({pos.x+(width-ImGui::CalcTextSize(label).x)/2,pos.y+35},tint,label);
                    }
                    draw->PushClipRect(pos,end,true);
                    draw->AddText({pos.x+7,pos.y+94},ImGui::GetColorU32(ImGuiCol_Text),item.name.c_str());
                    draw->PopClipRect();
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndChild();
    }

    // 選択したアセットの種類に応じて、詳細情報と利用できるプレビュー操作を切り替える。
    void Inspector()
    {
        ImGui::SeparatorText(Tr("Selection"));
        if (selected.empty())
        {
            ImGui::TextWrapped("%s", Tr("Select an asset to inspect it. Double-click to open."));
            return;
        }
        auto logical = Utf8(library->Logical(selected));
        ImGui::TextWrapped("%s",logical.empty() ? Utf8(selected).c_str() : logical.c_str());
        if (kind != Kind::Folder)
        {
            std::error_code ec;
            auto bytes = fs::file_size(selected,ec);
            if (!ec)
            {
                ImGui::TextDisabled("%s   %.1f KB",Labels[int(kind)],double(bytes)/1024);
            }
        }
        if (kind == Kind::Image)
        {
            auto pos = ImGui::GetCursorScreenPos();
            float size = ImGui::GetContentRegionAvail().x;
            ImGui::Dummy({size,size});
            if (!images.Draw(selected,pos,{size,size},true))
            {
                ImGui::TextDisabled("%s", Tr("Cannot decode image"));
            }
        }
        auto tool = library->Designer(selected);
        std::string label = tool.empty() ? Tr("Open") : Tr("Open in ") + tool;
        if (tool == Utf8(library->project.game.filename()))
        {
            label = Tr("Open Stage Editor");
        }
        if (kind == Kind::Audio)
        {
            label = Tr("Play");
        }
        if (kind == Kind::Model || kind == Kind::Image)
        {
            label = Tr("Preview");
        }
        if (kind == Kind::Other || (kind == Kind::Definition && tool.empty()))
        {
            label = Tr("Show in folder");
        }
        ImGui::BeginDisabled(logical.empty() && kind != Kind::Folder);
        if (ImGui::Button(label.c_str(),{-1,0}))
        {
            Try([&] { Open(); });
        }
        ImGui::EndDisabled();
        if (kind == Kind::Audio && ImGui::Button(Label("Stop"),{-1,0}))
        {
            Stop();
        }
        if (!logical.empty() && ImGui::Button(Label("Copy asset path"),{-1,0}))
        {
            if (SDL_SetClipboardText(logical.c_str()))
            {
                status = Tr("Path copied");
                failed = false;
            }
        }
        if (library->CanModify(selected))
        {
            if (kind != Kind::Folder && ImGui::Button(Label("Duplicate"),{-1,0}))
            {
                Ask("Duplicate",Utf8(selected.stem()) + "_copy" + Utf8(selected.extension()));
            }
            if (ImGui::Button(Label("Rename"),{-1,0}))
            {
                Ask("Rename",Utf8(selected.filename()));
            }
            if (toy::kit::gear::editor::DangerButton(Label("Delete..."),{-1,0}))
            {
                Ask("Delete");
            }
        }
        else if (kind != Kind::Folder)
        {
            ImGui::SeparatorText(Tr("Read only"));
            if (library->Managed(selected))
            {
                return;
            }
            ImGui::TextWrapped(Tr("Destination: %s"),Utf8(library->Logical(target)).c_str());
            if (ImGui::BeginCombo("##target",Tr("Choose Project folder")))
            {
                if (ImGui::Selectable("KitGear",target == library->root))
                {
                    target = library->root;
                }
                for (const auto& item : library->entries)
                {
                    if (item.kind != Kind::Folder)
                    {
                        break;
                    }
                    if (item.file.lexically_relative(library->root).generic_string().starts_with(".."))
                    {
                        continue;
                    }
                    if (ImGui::Selectable(Utf8(item.file.lexically_relative(library->root)).c_str(),item.file == target))
                    {
                        target = item.file;
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::Button(Label("Copy to Project"),{-1,0}))
            {
                Ask("Copy to Project",Utf8(selected.filename()));
            }
        }
    }

    void Preview()
    {
        if (ImGui::Button(Label("Back to assets")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            largeImage = false;
            Stop();
            return;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(Utf8(selected.filename()).c_str());
        auto pos = ImGui::GetCursorScreenPos();
        auto size = ImGui::GetContentRegionAvail();
        if (largeImage)
        {
            if (!images.Draw(selected,pos,size,true))
            {
                ImGui::TextDisabled("%s", Tr("Cannot decode image"));
            }
            return;
        }
        model.Draw(app);
    }

    void Browse()
    {
        ImGui::BeginDisabled(dialog.valid());
        if (ImGui::Button(Label("Switch game")))
        {
            Stop();
            library.reset();
            games = projects.FindGames();
            status.clear();
            ImGui::EndDisabled();
            return;
        }
        ImGui::SameLine();
        ImGui::Text("%s   /   %s",Utf8(library->project.game.filename()).c_str(),Utf8(library->Logical(folder)).c_str());
        if (ImGui::Button(Label("Refresh")))
        {
            refresh = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Open folder")))
        {
            Try([&] { Reveal(folder); });
        }
        ImGui::SameLine();
        bool writable = library->Writable(folder);
        ImGui::BeginDisabled(!writable);
        if (ImGui::Button(Label("New folder")))
        {
            Ask("New folder");
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Import...")))
        {
            auto reply = std::make_unique<std::promise<std::string>>();
            dialog = reply->get_future();
            SDL_ShowOpenFileDialog(FileChosen,reply.release(),app.GetSDLWindow(),nullptr,0,nullptr,false);
        }
        ImGui::EndDisabled();
        if (!writable)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", Tr("Read only"));
        }
        ImGui::Separator();
        auto size = ImGui::GetContentRegionAvail();
        float h = std::max(50.f,size.y-32);
        float left = std::min(230.f,size.x*.22f), right = std::min(280.f,size.x*.29f);
        ImGui::BeginChild("Folders",{left,h},ImGuiChildFlags_Borders);
        ImGui::SeparatorText(Tr("Project"));
        Tree(library->root,"KitGear");
        if (library->hasAssets)
        {
            Tree(library->assets,Tr("Assets"));
        }
        ImGui::SeparatorText(Tr("Shared"));
        Tree(library->kit,"Kit");
        Tree(library->engine,"Engine");
        expand = false;
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Content",{-right-ImGui::GetStyle().ItemSpacing.x,h});
        Grid();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Inspector",{0,h},ImGuiChildFlags_Borders);
        Inspector();
        ImGui::EndChild();
        ImGui::EndDisabled();
        Confirmation();
    }

    void Draw()
    {
        images.BeginFrame();
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        if (model.Active())
        {
            flags |= ImGuiWindowFlags_NoBackground;
        }
        ImGui::Begin(Label("Asset Browser"),nullptr,flags);
        if (!library)
        {
            ImGui::SetCursorPos({std::max(10.f,(vp->WorkSize.x-400)/2),vp->WorkSize.y*.18f});
            ImGui::BeginChild("Games",{400,-42});
            ImGui::SeparatorText(Tr("Asset Browser"));
            ImGui::TextUnformatted(Tr("Select a game to browse KitGear and Assets."));
            ImGui::Spacing();
            for (const auto& game : games)
            {
                if (ImGui::Button(Utf8(game.parent_path().filename()/game.filename()).c_str(),{-1,38}))
                {
                    Try([&] { OpenGame(game); });
                }
            }
            if (games.empty())
            {
                ImGui::TextWrapped("%s", Tr("Create a KitGear folder with Gear Config first."));
            }
            if (ImGui::Button(Label("Refresh")))
            {
                games = projects.FindGames();
            }
            ImGui::EndChild();
        }
        else if (model.Active() || largeImage)
        {
            Preview();
        }
        else
        {
            Browse();
        }
        if (!status.empty())
        {
            ImGui::TextColored(failed ? toy::kit::gear::theme::Error() : toy::kit::gear::theme::Accent(),"%s",status.c_str());
        }
        ImGui::End();
    }
};

Application::Application() = default;
Application::~Application() = default;
void Application::InitGame()
{
    GetRenderer()->SetClearColor(Vector3(.07f,.095f,.13f));
    GetRenderer()->GetLightingManager()->SetAmbientColor(Vector3(.7f,.7f,.7f));
    GetRenderer()->GetLightingManager()->SetDirectionalLight({
        .Position=Vector3(-4,8,5), .DiffuseColor=Vector3(.65f,.65f,.65f), .SpecColor=Vector3(.2f,.2f,.2f)});
    browser = std::make_unique<Workspace>(*this);
}
void Application::UpdateGame(float) { browser->Update(); }
void Application::ShutdownGame()
{
    browser->Stop();
    browser->panel.reset();
    // Keep the user texture alive until the ImGui renderer has released its GPU resources.
}
}
