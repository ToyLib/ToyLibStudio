#include "Entry.h"
#include "Workspace.h"
#include "GearUI/ImGuiSystem.h"

namespace flow_designer {
struct FlowDesigner::Session
{
    Workspace workspace;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;

    Session(FlowDesigner& app, const studio::ToolRequest& launch)
        : workspace(launch.game, launch.logical)
    {
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { workspace.Draw(); });
    }
};

FlowDesigner::FlowDesigner(studio::ToolRequest request) : launch(std::move(request)) {}
FlowDesigner::~FlowDesigner() = default;
void FlowDesigner::InitGame()
{
    mSession = std::make_unique<Session>(*this, launch);
}
void FlowDesigner::UpdateGame(float) {}
void FlowDesigner::ShutdownGame() { mSession.reset(); }
} // namespace flow_designer
