#include "Entry.h"
#include "GearUI/ImGuiSystem.h"
#include "KitStudio/StudioSettings.h"
#include "Projects.h"
#include "StandardAssets.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <optional>
#include <utility>

namespace studio {
using toy::kit::StudioPaths;
using toy::kit::StudioSettings;

struct StudioConfig::Workspace
{
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    std::vector<fs::path> games = config::Projects();
    fs::path game, pending;
    std::optional<StudioSettings> settings;
    std::string status;
    bool error = false;
    bool uninitialized = false;
    static constexpr ImVec4 accent{.4f, .9f, .75f, 1};
    static constexpr ImVec4 warning{1, .65f, .4f, 1};

    explicit Workspace(StudioConfig& app)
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
        settings.reset();
        uninitialized = false;
        status.clear();
        error = false;
        try
        {
            if (!fs::is_directory(game / StudioPaths::Root))
            {
                uninitialized = true;
                return;
            }
            settings.emplace(game);
            for (auto folder : StudioPaths::Folders)
            {
                settings->Value(folder);
            }
        }
        catch (const std::exception& e)
        {
            settings.reset();
            error = true;
            status = e.what();
        }
    }

    void RequestOpen(const fs::path& next)
    {
        if (settings && settings->Dirty())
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
            settings->Save();
            status = "Settings.json を保存しました。次回のゲーム・ツール起動時に反映されます。";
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
        ImGui::BeginDisabled(settings->Dirty());
        if (ImGui::Button("標準素材を複製"))
        {
            ImGui::OpenPopup("ToyKit Assets");
        }
        ImGui::EndDisabled();
        if (!ImGui::BeginPopup("ToyKit Assets"))
        {
            return;
        }
        ImGui::TextUnformatted("ゲーム側に複製します。同名ファイルは上書きしません。");
        ImGui::TextUnformatted("既存の参照は変わりません。各エディタで複製先を選んでください。");
        ImGui::Separator();
        for (size_t i = 0; i < std::size(config::StandardGroups); ++i)
        {
            const auto& group = config::StandardGroups[i];
            if (!ImGui::Selectable(group.label))
            {
                continue;
            }
            try
            {
                config::CopyStandardGroup(game, i);
                status = std::string(group.label) + " を複製しました。";
                error = false;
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
        ImGui::TextColored(warning, "このゲームは Studio 未導入です。");
        const auto target = Utf8(game / StudioPaths::Root);
        ImGui::TextWrapped("作成先  %s", target.c_str());
        ImGui::TextWrapped("標準フォルダーと Settings.json を作成し、各 Designer の一覧に追加します。");
        ImGui::TextDisabled("Assets やゲームコードは変更しません。");
        if (ImGui::Button("Studio 管理を開始…"))
        {
            ImGui::OpenPopup("Studio の作成");
        }
        if (ImGui::BeginPopupModal("Studio の作成", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("この場所に Studio を作成しますか？");
            ImGui::TextUnformatted(target.c_str());
            ImGui::Separator();
            for (auto folder : StudioPaths::Folders)
            {
                ImGui::BulletText("%s", folder);
            }
            if (ImGui::Button("作成", {105, 0}))
            {
                try
                {
                    config::Initialize(game);
                    Open(game);
                    if (settings)
                    {
                        status = "Studio を作成しました。";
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
            if (ImGui::Button("キャンセル"))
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
        ImGui::TableSetupColumn("標準名", ImGuiTableColumnFlags_WidthFixed, unit * 7);
        ImGui::TableSetupColumn("Studio からの相対パス", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("状態", ImGuiTableColumnFlags_WidthFixed, unit * 6);
        ImGui::TableSetupColumn("操作", ImGuiTableColumnFlags_WidthFixed, unit * 6);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (auto folder : StudioPaths::Folders)
        {
            ImGui::PushID(folder);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(folder);
            ImGui::TableSetColumnIndex(1);
            auto value = settings->Value(folder);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputText("##path", &value))
            {
                settings->Set(folder, value);
                status.clear();
            }
            ImGui::TableSetColumnIndex(2);
            const fs::path dir(std::u8string(value.begin(), value.end()));
            std::error_code ec;
            if (value.empty() || dir.has_root_path() || value.find_first_of("\\:") != std::string::npos ||
                std::find(dir.begin(), dir.end(), "..") != dir.end())
            {
                ImGui::TextColored(warning, "要確認");
            }
            else if (fs::is_directory(settings->File().parent_path() / dir, ec))
            {
                ImGui::TextColored(accent, "あり");
            }
            else
            {
                ImGui::TextColored(warning, "未作成");
            }
            ImGui::TableSetColumnIndex(3);
            ImGui::BeginDisabled(value == folder);
            if (ImGui::SmallButton("標準に戻す"))
            {
                settings->Set(folder, folder);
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
        ImGui::Begin("Studio Config", nullptr, ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(accent, "ToyLib Studio   /   Studio Config");
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("ゲーム");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .45f);
        if (ImGui::BeginCombo("##game", game.empty() ? "選択してください" : Utf8(game.filename()).c_str()))
        {
            for (const auto& path : games)
            {
                std::error_code ec;
                auto label = Utf8(path.filename());
                if (!fs::is_directory(path / StudioPaths::Root, ec))
                {
                    label += "  (未導入)";
                }
                if (ImGui::Selectable(label.c_str(), game == path) && game != path)
                {
                    RequestOpen(path);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("再読み込み"))
        {
            games = config::Projects();
            if (!games.empty())
            {
                RequestOpen(std::find(games.begin(), games.end(), game) == games.end() ? games.front() : game);
            }
            else if (!settings || !settings->Dirty())
            {
                game.clear();
                settings.reset();
                status.clear();
            }
        }
        if (game.empty())
        {
            ImGui::TextWrapped("Game 以下に対象のゲームがありません。");
        }
        else if (uninitialized)
        {
            InitializePanel();
        }
        if (settings)
        {
            ImGui::TextDisabled("%s", Utf8(settings->File()).c_str());
            ImGui::TextWrapped("保存しても既存のファイルは移動しません。変更したフォルダーに素材を移してください。");
            DirectoryTable();
            const bool dirty = settings->Dirty();
            ImGui::BeginDisabled(!dirty);
            if (ImGui::Button("保存", {110, 0}) ||
                (dirty && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)))
            {
                Save();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("すべて標準に戻す"))
            {
                settings->Reset();
                status.clear();
            }
            ImGui::SameLine();
            StandardAssets();
            if (settings->Dirty())
            {
                ImGui::SameLine();
                ImGui::TextColored(warning, "未保存");
            }
        }
        ImGui::PushStyleColor(ImGuiCol_Text, error ? warning : accent);
        ImGui::TextWrapped("%s", status.c_str());
        ImGui::PopStyleColor();
        if (!pending.empty())
        {
            ImGui::OpenPopup("未保存の変更");
        }
        if (ImGui::BeginPopupModal("未保存の変更", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("変更を破棄して読み込みますか？");
            if (ImGui::Button("破棄して読み込む"))
            {
                Open(std::exchange(pending, {}));
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル"))
            {
                pending.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }
};

StudioConfig::StudioConfig() = default;
StudioConfig::~StudioConfig() = default;
void StudioConfig::InitGame() { workspace = std::make_unique<Workspace>(*this); }
void StudioConfig::ShutdownGame() { workspace.reset(); }
} // namespace studio
