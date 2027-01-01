#pragma once

#include "GearEditor/SceneViewer.h"
#include "KitCore/Application/GameApplication.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Utils/Log.h"

namespace toy::launcher {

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
    kit::gear::SceneViewer::Attach(app, app.GetGameFlow(), phase.empty() ? stage : std::string{});
    // 開発者モードと登録シーンが確定するのは ConfigureGame の後。
    app.SetInitialSceneSelector([&app, stage = std::move(stage)](const kit::GameFlow&) {
        auto* ui = kit::gear::ImGuiSystem::Get(app);
        if (!ui || !ui->CanEditScenes())
        {
            return std::string{};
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
