#pragma once

#include "Engine/Core/Application.h"
#include "KitCore/Flow/GameFlow.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitCore/Project/ProjectDefinitionResolver.h"
#include "KitCharacter/Module/CharacterModule.h"
#include <functional>
#include <utility>

namespace toy::kit {

// Game/<project> を基点とするシーンベースのゲーム。
// 起動処理を追うときは、まず GameApplication.cpp の InitGame と StartProject を見る。
//   作品のコンストラクタで素材の場所とキャラクター型を登録する。
//   toy::Application::Initialize → InitGame → StartProject で作品設定と開始シーンを決める。
//   GameFlow::SetInitialScene → EnterScene → IScene::Init → InitScene で最初の画面を構築する。
//   起動後は UpdateGame → GameFlow::Update がフェードインを進め、操作可能になると Ready を通知する。
class GameApplication : public toy::Application
{
public:
    GameFlow& GetGameFlow() { return mFlow; }

    // ConfigureGame の後に一度だけ呼ぶ。空または未登録の ID は通常の開始シーンに戻す。
    using InitialSceneSelector = std::function<std::string(const GameFlow&)>;
    void SetInitialSceneSelector(InitialSceneSelector select, std::string phase = {})
    {
        mSelectInitial = std::move(select);
        mInitialPhase = std::move(phase);
    }

    // ツールが先に開いた場合だけコンストラクタを実行する。InitGame は呼ばない。
    template<class T>
    static bool LinkCharacters(const std::string& project)
    {
        if constexpr (std::is_base_of_v<GameApplication, T>)
        {
            return runtime::CharacterRegistry::Link(project, [] { T application; });
        }
        return false;
    }

protected:
    // InitGame で用意し、ShutdownGame で破棄する。作品のコンストラクタではまだ参照できない。
    ProjectDefinitionResolver& ProjectDefinitions() { return mDefinitions.value(); }

    // GameFlow.json のうち明示登録のない ID を、共通のシーン型で生成する。
    // 作品ごとに任意で指定する。Scene は ID を受け取るコンストラクタを持つ。

    template<class Scene, class... Args>
    void SetDefaultFlowScene(Args... args)
    {
        mDefaultFlowScene = [args...](const std::string& id) { return std::make_unique<Scene>(id, args...); };
    }

    // 型だけを登録する。Application が再生成されても同じ定義を重ねない。
    template<class T>
    void Register()
    {
        runtime::CharacterRegistry::AddModule(mProject, &CharacterModule::Install<T>);
    }

    // 第3引数の mount に AssetManager と作品ルート Game/<project> を渡す。
    explicit GameApplication(const std::string& project, std::string title = {},
                             void (&mount)(AssetManager&, const std::filesystem::path&) = ProjectPaths::Mount);

    // 作品の JSON を読み込んだ後、シーン登録前に C++ の共通設定を重ねる。
    virtual void ConfigureDefaults(ProjectDefaults&) {}

    // エンジン初期化後にシーンとメニューを登録し、最初のシーンの登録 ID を返す。
    // GameFlow.json があればその initial を優先する。空文字を返すとファイルが必須になる。
    // 例：flow.RegisterScene<RunScene>(); で登録し、RunScene::SceneID を返す。
    // 初期シーンを生成できない場合は InitGame が std::runtime_error を送出する。
    virtual std::string ConfigureGame(GameFlow& flow) = 0;

    const char* GetGameWindowTitle() const override { return mTitle.c_str(); }
    void InitGame() final;
    void ProcessInput(const InputState& input) final;
    void ProcessCapturedInput(const InputState& input) final { mFlow.ProcessInput(input); }
    void UpdateGame(float dt) final;
    void ShutdownGame() final;

private:
    std::string mProject;
    std::string mTitle;
    std::shared_ptr<const toy::AssetMountTable> mActiveMounts;
    std::optional<ProjectDefinitionResolver> mDefinitions;
    GameFlow mFlow;
    void StartProject(const char*& stage);
    InitialSceneSelector mSelectInitial;
    std::string mInitialPhase;
    std::function<std::unique_ptr<IScene>(const std::string&)> mDefaultFlowScene;
};

} // namespace toy::kit
