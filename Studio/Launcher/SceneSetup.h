#pragma once

#include "GearEditor/SceneViewer.h"
#include "KitCore/GameApplication.h"
#include "KitCore/DefinitionPaths.h"
#include "Utils/Log.h"

namespace toy::launcher {

// Studio がプロジェクトをマウントした後、アプリ初期化前に登録する。
inline void AttachSceneEditor(kit::GameApplication& app, std::string stage = {})
{
    if (!stage.empty())
    {
        const auto layout = toy::kit::DefinitionPaths::Scene(stage) / toy::kit::DefinitionPaths::LayoutFile;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(toy::kit::DefinitionPaths::ResolveMounted(*app.GetAssetManager(), layout), ec))
        {
            stage.clear();
        }
    }
    kit::gear::SceneViewer::Attach(app, app.GetGameFlow(), stage);
    // 開発者モードと登録シーンが確定するのは ConfigureGame の後。
    app.SetInitialSceneSelector([&app, stage = std::move(stage)](const kit::GameFlow& flow) {
        auto* ui = kit::gear::ImGuiSystem::Get(app);
        if (!ui || !ui->CanEditScenes())
        {
            return std::string{};
        }
        for (const auto& id : flow.RegisteredSceneIDs())
        {
            if (!toy::kit::DefinitionPaths::ValidId(id))
            {
                continue;
            }
            const auto dir = toy::kit::DefinitionPaths::ResolveMounted(*app.GetAssetManager(), toy::kit::DefinitionPaths::Scene(id));
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            if (ec)
            {
                LogError("Cannot create scene directory %s: %s", dir.string().c_str(), ec.message().c_str());
            }
        }
        return stage;
    });
}

inline void SetupGame(Application& app, std::string stage)
{
    if (auto* game = dynamic_cast<kit::GameApplication*>(&app))
    {
        AttachSceneEditor(*game, std::move(stage));
    }
}

} // namespace toy::launcher
