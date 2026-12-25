#include "Entry.h"
#include "FlowEditor.h"
#include "Launcher/AssetLaunch.h"

namespace flow_designer {
struct FlowDesigner::Workspace
{
    toy::kit::gear::EventPanel eventPanel;
    std::vector<fs::path> games = studio::FindGames();
    studio::Project project;
    FlowEditor editor{project, eventPanel};
    toy::kit::gear::ImGuiSystem::PanelHandle panel;

    explicit Workspace(FlowDesigner& app)
    {
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
        if (games.empty())
        {
            editor.status = "No KitGear projects found.";
            return;
        }
        auto& launch = toy::launcher::AssetLaunch::Current();
        if (!launch.game.empty())
        {
            editor.Open(launch.game);
            launch = {};
            return;
        }
        for (const auto& path : games)
        {
            if (fs::exists(path / "KitGear/GameFlow.json"))
            {
                editor.Open(path);
                return;
            }
        }
        editor.Open(games.front());
    }

    void Draw()
    {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Game Flow Designer",nullptr,ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({.4f,.9f,.75f,1},"GAME FLOW DESIGNER");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200);
        if (ImGui::BeginCombo("##game",Utf8(project.game.filename()).c_str()))
        {
            for (const auto& path : games)
            {
                if (ImGui::Selectable(Utf8(path.filename()).c_str(),path == project.game))
                {
                    editor.RequestOpen(path);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        eventPanel.Draw(project);
        ImGui::SameLine();
        editor.Draw();
        ImGui::End();
    }
};

FlowDesigner::FlowDesigner() = default;
FlowDesigner::~FlowDesigner() = default;
void FlowDesigner::InitGame() { mWorkspace = std::make_unique<Workspace>(*this); }
void FlowDesigner::UpdateGame(float) {}
void FlowDesigner::ShutdownGame() { mWorkspace.reset(); }
}
