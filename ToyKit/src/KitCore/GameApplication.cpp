#include "KitCore/GameApplication.h"
#include "KitStudio/StudioPaths.h"
#include "Audio/AudioSystem.h"
#include <stdexcept>
#include <utility>

namespace toy::kit {

GameApplication::GameApplication(const std::string& project, std::string title)
    : mProject(project), mTitle(title.empty() ? project : std::move(title)), mFlow(this)
{
    StudioPaths::MountProject(*GetAssetManager(), std::filesystem::path("Game") / project);
}

void GameApplication::InitGame()
{
    auto initial = ConfigureGame(mFlow);
    const auto file = GetAssetManager()->ResolvePath(toy::Mount::Studio, "GameFlow.json");
    auto select = std::exchange(mSelectInitial, {});
    const auto requested = select ? select(mFlow) : std::string{};
    const bool overrideInitial = !requested.empty() && mFlow.HasScene(requested);
    // 定義ファイルがある場合は、フロー内のシーンだけを開始候補にする。
    if (StudioPaths::IsManaged(*GetAssetManager()) && std::filesystem::exists(file))
    {
        auto definition = FlowDefinition::Load(file);
        if (overrideInitial && definition.scenes.contains(requested))
        {
            definition.initial = requested;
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
    if (overrideInitial)
    {
        initial = requested;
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
