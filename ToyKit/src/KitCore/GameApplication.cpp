#include "KitCore/FlowJson.h"
#include "KitCore/ProjectDefaultsJson.h"
#include "KitEvent/EventDocument.h"
#include "KitCore/GameApplication.h"
#include "KitCore/DefinitionPaths.h"
#include "Audio/AudioSystem.h"
#include <optional>
#include <stdexcept>
#include <utility>

namespace toy::kit {

GameApplication::GameApplication(const std::string& project, std::string title,
                                 void (&mount)(AssetManager&, const std::filesystem::path&))
    : mProject(project), mTitle(title.empty() ? project : std::move(title)), mFlow(this)
{
    mount(*GetAssetManager(), std::filesystem::path("Game") / project);
}

void GameApplication::InitGame()
{
    const auto& assets = *GetAssetManager();
    auto mounts = assets.PinMounts();
    const DefinitionPaths paths(assets);
    auto defaults = LoadProjectDefaults(paths);
    ConfigureDefaults(defaults);
    mFlow.mDefaults = std::move(defaults);
    const auto file = paths.Enabled() ? paths.Resolve(DefinitionPaths::Flow()) : std::filesystem::path{};
    RegisterProjectEvents(mFlow.GetEventRegistry(), paths);
    auto initial = ConfigureGame(mFlow);
    // Studio が開始候補を列挙する前に、フローの未登録ノードだけを補う。
    std::optional<FlowDefinition> definition;
    if (!file.empty() && std::filesystem::exists(file))
    {
        definition = ReadFlow(file);
        if (mDefaultFlowScene)
        {
            for (const auto& [id, node] : definition->scenes)
            {
                if (mFlow.HasScene(id)) continue;
                mFlow.RegisterScene(id, [create = mDefaultFlowScene, id] { return create(id); });
            }
        }
    }
    auto select = std::exchange(mSelectInitial, {});
    const auto requested = select ? select(mFlow) : std::string{};
    const bool overrideInitial = !requested.empty() && mFlow.HasScene(requested);
    // 定義ファイルがある場合は、フロー内のシーンだけを開始候補にする。
    if (definition)
    {
        if (overrideInitial && definition->scenes.contains(requested))
        {
            definition->initial = requested;
        }
        if (!mFlow.StartFlow(std::move(*definition)))
        {
            throw std::runtime_error("Cannot start flow: " + file.string());
        }
        mActiveMounts = std::move(mounts);
        return;
    }
    if (initial.empty())
    {
        throw std::runtime_error(file.empty() ? "No initial scene or definitions mount for " + mProject
                                              : "Missing required flow: " + file.string());
    }
    if (overrideInitial)
    {
        initial = requested;
    }
    if (!mFlow.SetInitialScene(initial))
    {
        throw std::runtime_error("Cannot start initial scene: " + initial);
    }
    mActiveMounts = std::move(mounts);
}

void GameApplication::ProcessInput(const InputState& input) { mFlow.ProcessInput(input); }
void GameApplication::UpdateGame(float dt) { mFlow.Update(dt); }

void GameApplication::ShutdownGame()
{
    mFlow.Shutdown();
    GetAudioSystem()->StopAllMusic();
    mActiveMounts.reset();
}

} // namespace toy::kit
