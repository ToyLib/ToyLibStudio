#include "KitCore/Application/GameApplication.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Audio/AudioSystem.h"
#include <optional>
#include <stdexcept>
#include <utility>

namespace toy::kit {

GameApplication::GameApplication(const std::string& project, std::string title,
                                 void (&mount)(AssetManager&, const std::filesystem::path&))
    : mProject(project), mTitle(title.empty() ? project : std::move(title)), mFlow(this)
{
    // ツールがキャラクター型の登録だけを行う場合もここを通る。作品定義の読み込みは InitGame まで待つ。
    try { mount(*GetAssetManager(), std::filesystem::path("Game") / project); }
    catch (const std::exception& e) { throw StartupError("Mounts", e.what()); }
}

void GameApplication::InitGame()
{
    // ToyLib が描画や音声を初期化した後に呼ぶ。stage は例外が発生した起動段階を示す。
    const char* stage = "Mounts";
    // 定義の解決から最初のシーン構築まで同じマウントを使い、成功時だけ保持を引き継ぐ。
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

    // ファイルの既定値に作品側の調整を加え、全シーンが参照する設定を確定する。
    stage = "Defaults";
    auto defaults = project.Defaults();
    ConfigureDefaults(defaults);
    mFlow.mDefaults = std::move(defaults);

    // 作品のイベントを先に登録し、ConfigureGame と後続の遷移条件の検証で同じ登録表を使う。
    stage = "Events";
    project.RegisterEvents(mFlow.GetEventRegistry());

    // 作品側でシーンの生成方法やメニューを登録する。戻り値はフロー定義がない場合の開始 ID。
    stage = "ConfigureGame";
    auto initial = ConfigureGame(mFlow);

    // GameFlow.json を検証してから、明示登録のない ID にだけ共通のシーン型を割り当てる。
    stage = "GameFlow";
    auto definition = project.Flow(mFlow.GetEventRegistry());
    const auto file = project.Paths().Resolve(DefinitionPaths::Flow());
    if (definition && mDefaultFlowScene)
    {
        for (const auto& [id, node] : definition->scenes)
        {
            if (mFlow.HasScene(id))
            {
                continue;
            }
            mFlow.RegisterScene(id, [create = mDefaultFlowScene, id] { return create(id); });
        }
    }

    // 登録が出そろった時点で起動先の指定を一度だけ受け取る。未登録の ID は採用しない。
    stage = "Initial scene";
    auto select = std::exchange(mSelectInitial, {});
    const auto phase = std::exchange(mInitialPhase, {});
    const auto requested = select ? select(mFlow) : std::string{};
    const bool overrideInitial = !requested.empty() && mFlow.HasScene(requested);
    // 定義ファイルがある場合は、フロー内のシーンだけを開始候補にする。
    if (definition)
    {
        const bool useSelection = overrideInitial && definition->scenes.contains(requested);
        if (useSelection)
        {
            definition->initial = requested;
        }
        if (!mFlow.StartFlowImpl(std::move(*definition), GameFlow::FlowSource::ValidatedFile,
                                 useSelection ? phase : std::string{}))
        {
            throw std::runtime_error("Cannot start flow: " + file.string());
        }
        return;
    }

    // フロー定義がない場合は ConfigureGame の戻り値が必須。起動先の指定だけでは開始しない。
    if (initial.empty())
    {
        throw std::runtime_error(file.empty() ? "No initial scene or definitions mount for " + mProject
                                              : "Missing required flow: " + file.string());
    }
    if (overrideInitial)
    {
        initial = requested;
    }
    if (!mFlow.SetInitialScene(initial, overrideInitial ? phase : std::string{}))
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
