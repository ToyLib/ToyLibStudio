#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include "Entry.h"
#include "GearUI/ImGuiSystem.h"
#include "../../../Game/ProjectData.h"
#include "Projects.h"
#include "KitStudio/Asset/StandardAssets.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <optional>
#include <utility>

namespace studio {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;



struct GearConfig::Workspace
{
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    std::vector<fs::path> games{config::Projects()};
    fs::path game, pending;
    std::optional<toy::kit::DirectorySettingsDocument> document;
    std::optional<toy::kit::DefinitionPaths> paths;
    std::string status;
    bool error{};
    bool uninitialized{};

    explicit Workspace(GearConfig& app)
    {
        if (!games.empty())
        {
            Open(games.front());
        }
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }

    void Open(fs::path next)
    {
        game = std::move(next);
        paths.reset();
        document.reset();
        uninitialized = false;
        status.clear();
        error = false;
        try
        {
            if (!fs::is_directory(game_entry::DefinitionRoot(game)))
            {
                uninitialized = true;
                return;
            }
            document.emplace(game_entry::SettingsFile(game));
        }
        catch (const std::exception& e)
        {
            document.reset();
            error = true;
            status = e.what();
        }
    }

    void RequestOpen(const fs::path& next)
    {
        if (document && document->Dirty())
        {
            pending = next;
        }
        else
        {
            Open(next);
        }
    }

    void Save()
    {
        try
        {
            document->Save();
            paths.reset();
            status = Tr("Settings.json saved. Changes apply when you next start a game or tool.");
            error = false;
        }
        catch (const std::exception& e)
        {
            status = e.what();
            error = true;
        }
    }

    void StandardAssets()
    {
        ImGui::BeginDisabled(document->Dirty());
        if (ImGui::Button(Label("Copy built-in assets")))
        {
            ImGui::OpenPopup("ToyKit Assets");
        }
        ImGui::EndDisabled();
        if (!ImGui::BeginPopup("ToyKit Assets"))
        {
            return;
        }
        ImGui::TextUnformatted(Tr("Copy into the game without overwriting existing files."));
        ImGui::TextUnformatted(Tr("Existing references stay unchanged. Select the copies in each editor."));
        ImGui::Separator();
        for (size_t i = 0; i < std::size(toy::kit::standard::StandardGroups); ++i)
        {
            const auto& group = toy::kit::standard::StandardGroups[i];
            if (!ImGui::Selectable(Label(group.label)))
            {
                continue;
            }
            try
            {
                if (!paths)
                {
                    const auto root = document->File().parent_path();
                    paths.emplace(game, toy::kit::DefinitionPaths::Config{root, document->settings.Directories(root)});
                }
                toy::kit::standard::CopyStandardGroup(*paths, i);
                status = std::string(Tr(group.label)) + Tr(" copied.");
                error = false;
            }
            catch (const toy::kit::standard::CopyError& e)
            {
                status = std::string(Tr(e.message)) + Utf8(e.file);
                error = true;
            }
            catch (const std::exception& e)
            {
                status = e.what();
                error = true;
            }
        }
        ImGui::EndPopup();
    }

    void InitializePanel()
    {
        ImGui::Separator();
        ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("KitGear is not set up for this game."));
        const auto target = Utf8(game_entry::DefinitionRoot(game));
        ImGui::TextWrapped(Tr("Destination  %s"), target.c_str());
        ImGui::TextWrapped("%s", Tr("Create default folders and Settings.json and list this game in the designers."));
        ImGui::TextDisabled("%s", Tr("Assets and game code will not change."));
        if (ImGui::Button(Label("Set up KitGear...")))
        {
            ImGui::OpenPopup(Label("Create KitGear"));
        }
        if (ImGui::BeginPopupModal(Label("Create KitGear"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Create KitGear here?"));
            ImGui::TextUnformatted(target.c_str());
            ImGui::Separator();
            for (auto folder : toy::kit::DefinitionPaths::Folders)
            {
                ImGui::BulletText("%s", toy::kit::DefinitionPaths::DefaultDirectory(folder));
            }
            if (ImGui::Button(Label("Create"), {105, 0}))
            {
                try
                {
                    config::Initialize(game);
                    Open(game);
                    if (document)
                    {
                        status = Tr("KitGear created.");
                    }
                }
                catch (const std::exception& e)
                {
                    error = true;
                    status = e.what();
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

    void DirectoryTable()
    {
        const float footer = ImGui::GetFrameHeightWithSpacing() * 3;
        const auto height = std::max(100.f, ImGui::GetContentRegionAvail().y - footer);
        if (!ImGui::BeginTable("Folders", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_BordersInnerH, {0, height}))
        {
            return;
        }
        const float unit = ImGui::GetFontSize();
        ImGui::TableSetupColumn(Label("Default name"), ImGuiTableColumnFlags_WidthFixed, unit * 11);
        ImGui::TableSetupColumn(Label("Path relative to KitGear"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Label("State"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
        ImGui::TableSetupColumn(Label("Operation"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (auto folder : toy::kit::DefinitionPaths::Folders)
        {
            ImGui::PushID(folder);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(toy::kit::DefinitionPaths::DefaultDirectory(folder));
            ImGui::TableSetColumnIndex(1);
            auto value = document->settings.Value(folder);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputText("##path", &value))
            {
                document->settings.Set(folder, value);
                status.clear();
            }
            ImGui::TableSetColumnIndex(2);
            const fs::path dir(std::u8string(value.begin(), value.end()));
            std::error_code ec;
            if (value.empty() || dir.has_root_path() || value.find_first_of("\\:") != std::string::npos ||
                std::find(dir.begin(), dir.end(), "..") != dir.end())
            {
                ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Check##Folder"));
            }
            else if (fs::is_directory(document->File().parent_path() / dir, ec))
            {
                ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("Exists"));
            }
            else
            {
                ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Missing"));
            }
            ImGui::TableSetColumnIndex(3);
            ImGui::BeginDisabled(value == toy::kit::DefinitionPaths::DefaultDirectory(folder));
            if (ImGui::SmallButton(Label("Restore default")))
            {
                document->settings.Set(folder, toy::kit::DefinitionPaths::DefaultDirectory(folder));
                status.clear();
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Studio の設定項目を表示し、編集した値をプロジェクトへ保存する操作を受け付ける。
    void Draw()
    {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Gear Config", nullptr, ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "ToyLib Studio   /   Gear Config");
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Tr("Games"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .45f);
        if (ImGui::BeginCombo("##game", game.empty() ? Tr("Select an item") : Utf8(game.filename()).c_str()))
        {
            for (const auto& path : games)
            {
                std::error_code ec;
                auto label = Utf8(path.filename());
                if (!fs::is_directory(game_entry::DefinitionRoot(path), ec))
                {
                    label += Tr("  (not set up)");
                }
                if (ImGui::Selectable(label.c_str(), game == path) && game != path)
                {
                    RequestOpen(path);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Reload")))
        {
            games = config::Projects();
            if (!games.empty())
            {
                RequestOpen(std::find(games.begin(), games.end(), game) == games.end() ? games.front() : game);
            }
            else if (!document || !document->Dirty())
            {
                game.clear();
                document.reset();
                status.clear();
            }
        }
        if (game.empty())
        {
            ImGui::TextWrapped("%s", Tr("No games available under Game."));
        }
        else if (uninitialized)
        {
            InitializePanel();
        }
        if (!document && error && !game.empty() && !uninitialized)
        {
            ImGui::TextDisabled("%s", Utf8(game_entry::SettingsFile(game)).c_str());
            if (ImGui::Button(Label("Restore all defaults")))
            {
                ImGui::OpenPopup("ResetSettings");
            }
            if (ImGui::BeginPopupModal("ResetSettings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextWrapped("%s", Tr("Back up the invalid settings and replace them with defaults?"));
                if (ImGui::Button(Label("Restore all defaults")))
                {
                    try
                    {
                        toy::kit::ResetInvalidDirectorySettings(game_entry::SettingsFile(game));
                        Open(game);
                    }
                    catch (const std::exception& e) { status = e.what(); }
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
        if (document)
        {
            ImGui::TextDisabled("%s", Utf8(document->File()).c_str());
            ImGui::TextWrapped("%s", Tr("Saving does not move files. Move assets to the updated folders."));
            DirectoryTable();
            const bool dirty = document->Dirty();
            ImGui::BeginDisabled(!dirty);
            if (ImGui::Button(Label("Save"), {110, 0}) ||
                (dirty && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)))
            {
                Save();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(Label("Restore all defaults")))
            {
                document->settings.Reset();
                status.clear();
            }
            ImGui::SameLine();
            StandardAssets();
            if (document->Dirty())
            {
                ImGui::SameLine();
                ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Unsaved"));
            }
        }
        ImGui::PushStyleColor(ImGuiCol_Text, error ? toy::kit::gear::theme::Warning() : toy::kit::gear::theme::Accent());
        ImGui::TextWrapped("%s", status.c_str());
        ImGui::PopStyleColor();
        if (!pending.empty())
        {
            ImGui::OpenPopup(Label("Unsaved changes"));
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard changes and reload?"));
            if (ImGui::Button(Label("Discard and reload")))
            {
                Open(std::exchange(pending, {}));
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                pending.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }
};

GearConfig::GearConfig() = default;
GearConfig::~GearConfig() = default;
void GearConfig::InitGame() { workspace = std::make_unique<Workspace>(*this); }
void GearConfig::ShutdownGame() { workspace.reset(); }
} // namespace studio
