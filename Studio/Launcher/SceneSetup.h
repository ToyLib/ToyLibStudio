#pragma once

#include "GearDebug/DebugMonitor.h"
#include "GearEditor/SceneViewer.h"
#include "KitCore/GameApplication.h"
#include "KitStudio/StudioPaths.h"
#include "Utils/Log.h"

namespace toy::launcher {

// Studio がプロジェクトをマウントした後、アプリ初期化前に登録する。
inline void AttachSceneEditor(kit::GameApplication& app, std::string stage = {})
{
    if (!stage.empty())
    {
        const auto layout = kit::StudioPaths::Scene(stage) / "Layout.json";
        std::error_code ec;
        if (!std::filesystem::is_regular_file(app.GetAssetManager()->ResolveLogicalPath(layout), ec))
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
            if (!kit::StudioPaths::ValidId(id))
            {
                continue;
            }
            const auto dir = app.GetAssetManager()->ResolveLogicalPath(kit::StudioPaths::Scene(id));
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

inline void SetupTool(Application& app, std::string)
{
    kit::gear::DebugMonitor::Attach(app);
}

inline void SetupGame(Application& app, std::string stage)
{
    kit::gear::DebugMonitor::Attach(app);
    if (auto* game = dynamic_cast<kit::GameApplication*>(&app))
    {
        AttachSceneEditor(*game, std::move(stage));
    }
}

} // namespace toy::launcher
