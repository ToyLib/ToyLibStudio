#include "Launcher/AssetLaunch.h"
#include "Entry.h"
#include "GearUI/ImGuiSystem.h"
#include "Editor.h"

namespace studio {
struct ProjectileDesigner::Workspace
{
    projectile_editor::Editor editor;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    explicit Workspace(ProjectileDesigner& app) : editor(app)
    {
        auto launch = std::exchange(toy::launcher::AssetLaunch::Current(), {});
        if (!launch.game.empty())
        {
            editor.pending = launch.game;
            editor.initialFile = launch.logical.filename();
        }
        panel = toy::kit::gear::ImGuiSystem::Get(app)->RegisterPanel([this] { editor.Draw(); });
    }
};

ProjectileDesigner::ProjectileDesigner() = default;
ProjectileDesigner::~ProjectileDesigner() = default;
void ProjectileDesigner::InitGame() { workspace = std::make_unique<Workspace>(*this); }
void ProjectileDesigner::UpdateGame(float dt) { workspace->editor.Update(dt); }
void ProjectileDesigner::ShutdownGame() { workspace.reset(); }
}
