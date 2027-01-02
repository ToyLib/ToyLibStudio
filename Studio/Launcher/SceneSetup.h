#pragma once

#include "GearEditor/SceneViewer.h"
#include "AssetLaunch.h"
#include "GearEditor/PhaseMonitor.h"
#include "Engine/Core/ApplicationEntry.h"
#include <SDL3/SDL_events.h>
#include "KitCore/Application/GameApplication.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Utils/Log.h"

namespace toy::launcher {

inline void OpenPhaseDesigner(kit::GameApplication& app, const kit::gear::PhaseJump& jump,
                              const std::shared_ptr<kit::PhaseHistory>& history)
{
    auto launch = AssetLaunch::Current();
    if (launch.game.empty())
    {
        launch.game = std::filesystem::absolute(kit::ProjectPaths::Base(*app.GetAssetManager())).lexically_normal();
        launch.logical = kit::DefinitionPaths::Flow();
    }
    launch.phaseHistory = history;
    launch.phaseJump = std::make_shared<kit::gear::PhaseJump>(jump);
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    if (!SDL_PushEvent(&quit))
    {
        throw std::runtime_error(SDL_GetError());
    }
    AssetLaunch::Current() = std::move(launch);
    GetLaunchOptions().nextGame = "FlowDesigner";
}

// Studio がプロジェクトをマウントした後、アプリ初期化前に登録する。
inline void AttachSceneEditor(kit::GameApplication& app, std::string stage = {}, std::string phase = {})
{
    if (!stage.empty() && phase.empty())
    {
        const auto layout = toy::kit::DefinitionPaths::ScenePath(stage, toy::kit::DefinitionPaths::SceneFile::Layout);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(toy::kit::DefinitionPaths(*app.GetAssetManager()).Source(layout), ec))
        {
            stage.clear();
        }
    }
    auto& viewer = kit::gear::SceneViewer::Attach(app, app.GetGameFlow(), phase.empty() ? stage : std::string{});
    viewer.onPhaseJump = [&app](const kit::gear::PhaseJump& jump, const std::shared_ptr<kit::PhaseHistory>& history)
    {
        OpenPhaseDesigner(app, jump, history);
    };
    // 開発者モードと登録シーンが確定するのは ConfigureGame の後。
    const bool fromPhase = !phase.empty();
    app.SetInitialSceneSelector([&app, &viewer, fromPhase, stage = std::move(stage)](const kit::GameFlow&) {
        auto* ui = kit::gear::ImGuiSystem::Get(app);
        if (!ui || !ui->CanEditScenes())
        {
            return std::string{};
        }
        if (fromPhase)
        {
            AssetLaunch::Current().phaseHistory = viewer.ShowPhaseMonitor();
        }
        return stage;
    }, std::move(phase));
}

inline void SetupGame(Application& app, std::string stage, std::string phase)
{
    if (auto* game = dynamic_cast<kit::GameApplication*>(&app))
    {
        AttachSceneEditor(*game, std::move(stage), std::move(phase));
    }
}

} // namespace toy::launcher
