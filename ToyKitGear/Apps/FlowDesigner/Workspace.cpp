#include "ToolApplication.h"
#include "Workspace.h"
#include "Launcher/AssetLaunch.h"
#include "GearUI/ImGuiSystem.h"

namespace flow_designer {
struct FlowDesigner::Session
{
    Workspace workspace;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;

    Session(FlowDesigner& app, const toy::launcher::AssetLaunch& launch)
        : workspace(launch.game, launch.logical)
    {
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { workspace.Draw(); });
    }
};

FlowDesigner::FlowDesigner() = default;
FlowDesigner::~FlowDesigner() = default;
void FlowDesigner::InitGame()
{
    mSession = std::make_unique<Session>(*this, std::exchange(toy::launcher::AssetLaunch::Current(), {}));
}
void FlowDesigner::UpdateGame(float) {}
void FlowDesigner::ShutdownGame() { mSession.reset(); }
} // namespace flow_designer
