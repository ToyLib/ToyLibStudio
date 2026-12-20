#pragma once

#include "Engine/Core/Application.h"
#include "KitCore/GameFlow.h"
#include "KitCore/ProjectPaths.h"
#include "KitCharacter/CharacterModule.h"
#include <functional>
#include <utility>

namespace toy::kit {

// Game/<project> を基点とするシーンベースのゲーム。
class GameApplication : public toy::Application
{
public:
    GameFlow& GetGameFlow() { return mFlow; }

    // ConfigureGame の後に一度だけ呼ぶ。空または未登録の ID は通常の開始シーンに戻す。
    using InitialSceneSelector = std::function<std::string(const GameFlow&)>;
    void SetInitialSceneSelector(InitialSceneSelector select) { mSelectInitial = std::move(select); }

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
    // 型だけを登録する。Application が再生成されても同じ定義を重ねない。
    template<class T>
    void Register()
    {
        runtime::CharacterRegistry::AddModule(mProject, &CharacterModule::Install<T>);
    }

    // Studio の定義を使う作品は第3引数に StudioPaths::Mount を指定する。
    explicit GameApplication(const std::string& project, std::string title = {},
                             void (&mount)(AssetManager&, const std::filesystem::path&) = ProjectPaths::Mount);

    // エンジン初期化後にシーンとメニューを登録し、最初のシーンの登録 ID を返す。
    // Studio 使用時は GameFlow.json を優先。空文字を返すとファイル必須。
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
    GameFlow mFlow;
    InitialSceneSelector mSelectInitial;
};

} // namespace toy::kit
