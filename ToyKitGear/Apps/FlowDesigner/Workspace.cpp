#include "Entry.h"
#include "Workspace.h"
#include "Launcher/AssetLaunch.h"
#include "Engine/Core/ApplicationEntry.h"
#include <SDL3/SDL_events.h>
#include "GearUI/ImGuiSystem.h"

namespace flow_designer {
struct FlowDesigner::Session
{
    Workspace workspace;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    std::vector<fs::path> playableProjects;

    void PlayPhase()
    {
        using Paths = toy::kit::DefinitionPaths;
        const auto& project = workspace.project;
        const auto& phases = workspace.phases;
        if (workspace.FlowDirty() || workspace.doc.Dirty() || phases.draft.Dirty() || project.Events()->Dirty())
        {
            throw std::runtime_error(Tr("Save all edits before playing."));
        }
        if (std::ranges::none_of(playableProjects, [&](const auto& path)
        {
            std::error_code ec;
            return fs::equivalent(path, project.game, ec);
        }))
        {
            throw std::runtime_error(Tr("This build cannot play this project from a phase."));
        }

        const auto directory = phases.draft.file.parent_path();
        const auto scene = Utf8(directory.filename());
        toy::kit::PhaseFile saved;
        saved.Open(project.Paths(), directory);
        if (!saved.source || !saved.data.phases.contains(phases.selected))
        {
            throw std::runtime_error(Tr("Save or reload the selected phase before playing."));
        }
        const auto flow = workspace.flow.File();
        if (fs::exists(flow) && !toy::kit::ReadFlowDocument(flow).scenes.contains(scene))
        {
            throw std::runtime_error(Tr("Add the scene to the game flow before playing."));
        }

        // Asset Browser と同じく、終了イベントでランチャーに制御を戻す。
        auto& launch = toy::launcher::AssetLaunch::Current();
        launch = {project.game, Paths::ScenePath(scene, Paths::SceneFile::Phases), phases.selected};
        auto& next = toy::GetLaunchOptions().nextGame;
        next = Utf8(project.game.filename());
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        if (!SDL_PushEvent(&quit))
        {
            next.clear();
            launch = {};
            throw std::runtime_error(SDL_GetError());
        }
    }

    Session(FlowDesigner& app, const toy::launcher::AssetLaunch& launch)
        : workspace(launch.game, launch.logical)
        , playableProjects(launch.playableProjects)
    {
        workspace.history = launch.phaseHistory;
        workspace.historyProject = workspace.project.game;
        if (!launch.phase.empty() && workspace.phases.Phases().contains(launch.phase))
        {
            workspace.VisitBranch(workspace.phases.draft.file.parent_path(), launch.phase);
        }
        if (launch.phaseJump)
        {
            workspace.FollowLive(*launch.phaseJump);
        }
        workspace.playPhase = [this, &app]()
        {
            if (!app.IsDeveloperMode())
            {
                throw std::runtime_error(Tr("Enable developer mode to play from a phase."));
            }
            PlayPhase();
        };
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
