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
    try { mount(*GetAssetManager(), std::filesystem::path("Game") / project); }
    catch (const std::exception& e) { throw StartupError("Mounts", e.what()); }
}

void GameApplication::InitGame()
{
    const char* stage = "Mounts";
    auto mounts = GetAssetManager()->PinMounts();
    try
    {
        mDefinitions.emplace(DefinitionPaths(*GetAssetManager()));
        StartProject(stage);
        mActiveMounts = std::move(mounts);
    }
    catch (const StartupError&) { throw; }
    catch (const std::exception& e) { throw StartupError(stage, e.what()); }
}

void GameApplication::StartProject(const char*& stage)
{
    auto& project = ProjectDefinitions();
    stage = "Defaults";
    auto defaults = project.Defaults();
    ConfigureDefaults(defaults);
    mFlow.mDefaults = std::move(defaults);
    stage = "Events";
    project.RegisterEvents(mFlow.GetEventRegistry());
    stage = "ConfigureGame";
    auto initial = ConfigureGame(mFlow);
    stage = "GameFlow";
    auto definition = project.Flow(mFlow.GetEventRegistry());
    const auto file = project.Paths().Resolve(DefinitionPaths::Flow());
    if (definition && mDefaultFlowScene)
    {
        for (const auto& [id, node] : definition->scenes)
        {
            if (mFlow.HasScene(id)) continue;
            mFlow.RegisterScene(id, [create = mDefaultFlowScene, id] { return create(id); });
        }
    }
    stage = "Initial scene";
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
        if (!mFlow.StartFlowImpl(std::move(*definition), GameFlow::FlowSource::ValidatedFile))
        {
            throw std::runtime_error("Cannot start flow: " + file.string());
        }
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
}

void GameApplication::ProcessInput(const InputState& input) { mFlow.ProcessInput(input); }
void GameApplication::UpdateGame(float dt) { mFlow.Update(dt); }

void GameApplication::ShutdownGame()
{
    mFlow.Shutdown();
    GetAudioSystem()->StopAllMusic();
    mDefaultFlowScene = {};
    mDefinitions.reset();
    mActiveMounts.reset();
}

} // namespace toy::kit
