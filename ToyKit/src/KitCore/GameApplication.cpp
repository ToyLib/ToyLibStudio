#include "KitStudio/AssetLaunch.h"
#include "Utils/Log.h"
#include "KitCore/GameApplication.h"
#include "KitStudio/StudioPaths.h"
#include "Audio/AudioSystem.h"
#include <stdexcept>
#include <utility>

namespace toy::kit {

GameApplication::GameApplication(const std::string& project, std::string title)
    : mProject(project), mTitle(title.empty() ? project : std::move(title)), mFlow(this)
{
    ImGuiSystem::Attach(*this);
    StudioPaths::MountProject(*GetAssetManager(), std::filesystem::path("Game") / project);
}

void GameApplication::InitGame()
{
    auto initial = ConfigureGame(mFlow);
    auto launch = std::exchange(AssetLaunch::Current(), {});
    if (!launch.game.empty())
    {
        auto scene = launch.logical.parent_path().filename().string();
        if (mFlow.HasScene(scene))
        {
            initial = scene;
        }
        else
        {
            launch = {};
        }
    }
    const auto file = GetAssetManager()->ResolvePath(toy::Mount::Studio, "GameFlow.json");
    const bool managed = StudioPaths::IsManaged(*GetAssetManager());
    if (managed && IsDeveloperMode())
    {
        // 未訪問のシーンも Flow Designer で選択できるよう、登録 ID ごとに作成する。
        for (const auto& id : mFlow.RegisteredSceneIDs())
        {
            if (!StudioPaths::ValidId(id))
            {
                continue;
            }
            const auto dir = GetAssetManager()->ResolveLogicalPath(StudioPaths::Scene(id));
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            if (ec)
            {
                toy::LogError("Cannot create scene directory %s: %s", dir.string().c_str(), ec.message().c_str());
            }
        }
    }
    // Studio 管理下で GameFlow.json があれば、その開始シーンを優先する。
    // 定義が壊れている場合は起動を中断し、ConfigureGame の戻り値への切り替えは行わない。
    if (managed && std::filesystem::exists(file))
    {
        auto definition = FlowDefinition::Load(file);
        if (!launch.game.empty() && definition.scenes.contains(initial))
        {
            definition.initial = initial;
        }
        else
        {
            launch = {};
        }
        if (!launch.game.empty())
        {
            mFlow.OpenStageAfterFadeIn();
        }
        if (!mFlow.StartFlow(std::move(definition)))
        {
            throw std::runtime_error("Cannot start flow: " + file.string());
        }
        return;
    }
    if (initial.empty())
    {
        throw std::runtime_error("Missing required flow: " + file.string());
    }
    if (!launch.game.empty())
    {
        mFlow.OpenStageAfterFadeIn();
    }
    if (!mFlow.SetInitialScene(initial))
    {
        throw std::runtime_error("Cannot start initial scene: " + initial);
    }
}

void GameApplication::ProcessInput(const InputState& input) { mFlow.ProcessInput(input); }
void GameApplication::UpdateGame(float dt) { mFlow.Update(dt); }

void GameApplication::ShutdownGame()
{
    mFlow.Shutdown();
    GetAudioSystem()->StopAllMusic();
}

} // namespace toy::kit
