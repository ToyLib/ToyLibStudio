#pragma once

#include "KitScene/IScene.h"
#include "KitEvent/Signal.h"
#include "KitEvent/EventBus.h"
#include "KitUI/Menu/PauseMenu.h"
#include <memory>
#include "KitCore/Flow/FlowDefinition.h"

namespace toy::kit {

// 通常の遷移は Running → FadeOut → SwitchScene → LoadScene → FadeIn → Running。
// 列挙値の並びと実行順は異なる。Stopped は Shutdown 後の終端状態。
enum class FlowState
{
    Running,
    FadeOut,
    SwitchScene,
    FadeIn,
    LoadScene,
    Stopped
};


//=============================================================================
// GameFlow
//  シーンの切り替えとフェード、ポーズ中の入力・更新を管理する。
//  旧シーンの終了と次のシーンの構築は別フレームで行い、暗転中に旧 Actor の破棄を待つ。
//=============================================================================
class GameFlow
{
public:
    explicit GameFlow(class toy::Application* app, ProjectDefaults defaults = {});

    const ProjectDefaults& Defaults() const;

    // 購読者がいる間だけフェーズ判定の履歴を記録する。
    std::shared_ptr<PhaseHistory> WatchPhases();
    EventBus& GetEventBus() { return *mBus; }
    EventRegistry& GetEventRegistry() { return mBus->Registry(); }
    const EventRegistry& GetEventRegistry() const { return mBus->Registry(); }


    // Application::ShutdownGame() から呼ぶ。終了したフローは再利用しない。
    void Shutdown();

    // RegisteredSceneIDs() は登録順に返す。無効な ID、重複 ID、空の生成関数、Shutdown 後の登録は false を返す。
    // 登録時は生成関数だけを保存し、ID 指定の SetInitialScene / RequestChange でシーンを生成する。
    // 引数を省略すると Scene::SceneID を使う。登録 ID がイベント、定義の読み込み、編集先に共通のシーン ID になる。
    template<class Scene>
    bool RegisterScene(std::string id = Scene::SceneID)
    {
        return RegisterScene(std::move(id), [] { return std::make_unique<Scene>(); });
    }
    bool RegisterScene(std::string id, IScene::ReloadFactory create);
    bool StartFlow(FlowDefinition definition);
    void EmitSignal(EventEmissionDesc emission, std::source_location location = std::source_location::current())
    {
        mBus->EmitSignal(std::move(emission), {}, 0, location);
    }
    void EmitSignal(std::string_view name, EventPayload payload = {},
                    std::source_location location = std::source_location::current())
    {
        mBus->EmitSignal(name, std::move(payload), {}, location);
    }
    bool HasScene(const std::string& id) const;
    std::vector<std::string> RegisteredSceneIDs() const;

    // 現在のシーンは Unload までの借用。直接渡したシーンとシーン不在時の登録 ID は空。
    IScene* CurrentScene() const { return mCurrentScene.get(); }
    std::string CurrentRegisteredID() const;
    bool IsSceneReady() const;
    bool CanRequestChange() const; // Init 中や予約の上書きも含む

    // 最初の予約成立時、操作可能になった時、終了時（Unload 前）に同期通知。
    // 購読側が戻り値を保持し、参照先を破棄する前に解放する。通知中の追加登録は不可。
    enum class SceneEvent { ChangeAccepted, Ready, Shutdown };
    [[nodiscard]] std::shared_ptr<void> SubscribeSceneEvents(Signal<SceneEvent>::Handler handler)
    {
        if (mState == FlowState::Stopped || !handler)
        {
            return {};
        }
        return mSceneEvents.Subscribe(std::move(handler));
    }

    // 登録済みの ID を指定する。開始済みの場合やシーンを生成できない場合は false を返す。
    bool SetInitialScene(const std::string& id, const std::string& phase = {});

    // 呼び出し中にシーンを生成し、遷移を予約できれば true を返す。
    // Init は暗転後の Update で呼ぶ。予約が上書きされたシーンには Init を呼ばない。
    bool RequestChange(const std::string& id);
    // 登録済みの現在のシーンを作り直す。遷移中や予約済みの場合は何もしない。
    bool RequestRestart();
    enum class PhaseStartMode { Direct, Retry };
    // 空の登録 ID は直接生成した現在のシーンを再生成する。
    bool RequestPhaseStart(const std::string& id, const std::string& phase,
                           PhaseStartMode mode = PhaseStartMode::Direct);

    // 起動時に最初のシーンを設定する。以降の変更は RequestChange() を使う。
    template<class Scene>
    void SetInitialScene(std::unique_ptr<Scene> scene)
    {
        SetInitialScene(IScene::PrepareScene(std::move(scene)));
    }
    void SetInitialScene(std::unique_ptr<class IScene> scene);
    void SetInitialScene(std::nullptr_t) {}

    // 行き先だけを予約する。複数の要求があれば最後の行き先を使う。
    template<class Scene>
    void RequestChange(std::unique_ptr<Scene> scene)
    {
        RequestChange(IScene::PrepareScene(std::move(scene)));
    }
    void RequestChange(std::unique_ptr<class IScene> next);
    void RequestChange(std::nullptr_t) {}

    void ProcessInput(const struct InputState& input);
    void Update(float deltaTime);

    //--------------------------------------------------------
    // ポーズメニュー（標準機能。使うゲームだけ有効にする）
    //  - toggleButton で開閉。設定は全 Scene で共通。items の通知元 ID は "pause"
    //  - 項目：再開 → Scene::GetPauseMenuItems() → desc.items → やり直す → タイトルへ
    //  - Scene::AllowsPause() が false の Scene では開かない
    //--------------------------------------------------------
    bool EnablePauseMenu(const PauseMenuDesc& desc = {}, MenuHandler handler = {});
    bool TogglePauseMenu();
    bool IsPauseMenuOpen() const;
    void ClosePauseMenu();

private:
    struct SceneEntry { std::string id; IScene::ReloadFactory create; };
    std::vector<SceneEntry> mScenes;
    std::unique_ptr<IScene> CreateScene(const std::string& id) const;

    void UnloadCurrentScene();
    void EnterScene(std::unique_ptr<IScene> scene);
    enum class FlowSource { Caller, ValidatedFile };
    bool StartFlowImpl(FlowDefinition definition, FlowSource source, const std::string& phase = {});

    void OpenPauseMenu();

private:
    class toy::Application* mApp{};
    struct SceneContext mCtx;
    ProjectDefaults mDefaults;

    friend class IScene;
    void SetFade(float alpha);
    friend class GameApplication;
    bool HandleEvent(const Event& event);
    std::vector<int> mRouteCounts;
    FlowDefinition mDefinition;
    std::weak_ptr<PhaseHistory> mPhaseHistory;
    std::shared_ptr<EventBus> mBus{std::make_shared<EventBus>()};
    std::unique_ptr<class IScene> mCurrentScene;
    std::unique_ptr<class IScene> mPendingScene;


    Signal<SceneEvent> mSceneEvents;
    FlowState mState{FlowState::Running};

    // ポーズメニュー（画面は現在の Scene が所有）
    bool                     mPauseEnabled{};
    PauseMenuDesc            mPauseDesc;
    MenuHandler              mPauseHandler;
    toy::ChoiceListActor*    mPauseMenu{};

    float mFadeAlpha;
    float mFadeOutSec;
    float mFadeInSec;
};

} // namespace toy::kit
