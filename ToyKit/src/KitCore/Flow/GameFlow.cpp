#include "Utils/Log.h"
#include "KitCore/Flow/GameFlow.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <utility>
#include "KitScene/IScene.h"
#include "Render/IRenderer.h"
#include "Engine/Core/Application.h"
#include "UI/UIStack.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

namespace {
void WaitRendererIdleSafe(toy::Application* app)
{
    if (!app)
    {
        return;
    }

    auto* renderer = app->GetRenderer();
    if (!renderer)
    {
        return;
    }

    renderer->WaitIdle();
}
} // namespace

std::shared_ptr<PhaseHistory> GameFlow::WatchPhases()
{
    auto history = mPhaseHistory.lock();
    if (!history)
    {
        history = std::make_shared<PhaseHistory>();
        mPhaseHistory = history;
    }
    return history;
}

GameFlow::GameFlow(toy::Application* app, ProjectDefaults defaults)
    : mApp(app)
    , mDefaults(std::move(defaults))
    , mFadeAlpha(0.0f)
    , mFadeOutSec(1.25f)
    , mFadeInSec(1.25f)
{
    mCtx.app = app;
}

const ProjectDefaults& GameFlow::Defaults() const
{
    return mDefaults;
}

bool GameFlow::StartFlow(FlowDefinition definition)
{
    return StartFlowImpl(std::move(definition), FlowSource::Caller);
}

bool GameFlow::StartFlowImpl(FlowDefinition definition, FlowSource source, const std::string& phase)
{
    if (mCurrentScene || mState != FlowState::Running)
    {
        return false;
    }
    // ファイル由来の定義は読み込み時に検証済み。どちらの経路でも全シーンの登録をここで確認する。
    if (source == FlowSource::Caller)
    {
        definition.Validate(&mBus->Registry());
    }
    for (const auto& [id, node] : definition.scenes)
    {
        if (!HasScene(id))
        {
            throw std::runtime_error("Unregistered flow scene: " + id);
        }
    }
    // EnterScene が開始シーンの遷移条件を参照するため、生成前にフローを保存する。
    mDefinition = std::move(definition);
    if (SetInitialScene(mDefinition.initial, phase))
    {
        return true;
    }
    mDefinition = {};
    return false;
}

bool GameFlow::HandleEvent(const Event& event)
{
    if (!mCurrentScene || !mCurrentScene->mRegistered || mPendingScene || !ReachesSceneTransitions(event.scope))
    {
        return false;
    }
    auto it = mDefinition.scenes.find(mCurrentScene->mSceneID);
    if (it == mDefinition.scenes.end())
    {
        return false;
    }
    const auto& routes = it->second.routes;
    for (size_t i = 0; i < routes.size(); ++i)
    {
        if (routes[i].when.Advance(event, mRouteCounts[i]))
        {
            return RequestChange(routes[i].target);
        }
    }
    return false;
}

bool IScene::RequestChange(const std::string& id)
{
    return mFlow && mFlow->RequestChange(id);
}

bool IScene::RequestRestart()
{
    return mFlow && mFlow->RequestRestart();
}

std::string GameFlow::CurrentRegisteredID() const
{
    return mCurrentScene && mCurrentScene->mRegistered ? mCurrentScene->mSceneID : std::string{};
}

bool GameFlow::IsSceneReady() const
{
    return mState == FlowState::Running && mCurrentScene && !mPendingScene;
}

bool GameFlow::CanRequestChange() const
{
    return mState != FlowState::Stopped && (mCurrentScene || mState == FlowState::LoadScene);
}

bool GameFlow::RequestRestart()
{
    return IsSceneReady() && mCurrentScene->mRegistered && RequestChange(mCurrentScene->mSceneID);
}

bool GameFlow::RequestPhaseStart(const std::string& id, const std::string& phase, PhaseStartMode mode)
{
    if (!IsSceneReady() || phase.empty())
    {
        return false;
    }
    auto scene = id.empty() ? mCurrentScene->CreateSceneReload() : CreateScene(id);
    if (!scene)
    {
        return false;
    }
    scene->mEntryPhase = phase;
    scene->mDirectPhaseStart = mode == PhaseStartMode::Direct;
    RequestChange(std::move(scene));
    return true;
}

bool GameFlow::HasScene(const std::string& id) const
{
    return std::ranges::any_of(mScenes, [&](const auto& scene) { return scene.id == id; });
}

std::vector<std::string> GameFlow::RegisteredSceneIDs() const
{
    std::vector<std::string> ids;
    ids.reserve(mScenes.size());
    for (const auto& scene : mScenes)
    {
        ids.push_back(scene.id);
    }
    return ids;
}

bool GameFlow::RegisterScene(std::string id, IScene::ReloadFactory create)
{
    if (!DefinitionPaths::ValidId(id) || !create || mState == FlowState::Stopped)
    {
        return false;
    }
    if (HasScene(id))
    {
        return false;
    }
    mScenes.push_back({std::move(id), std::move(create)});
    return true;
}

std::unique_ptr<IScene> GameFlow::CreateScene(const std::string& id) const
{
    for (const auto& entry : mScenes)
    {
        if (entry.id != id)
        {
            continue;
        }
        auto create = entry.create;
        auto scene = create();
        if (!scene)
        {
            break;
        }
        scene->mSceneID = id;
        scene->mRegistered = true;
        scene->SetReloadFactory(std::move(create));
        return scene;
    }
    toy::LogError("Cannot create scene: %s", id.c_str());
    return nullptr;
}

bool GameFlow::SetInitialScene(const std::string& id, const std::string& phase)
{
    if (mCurrentScene || mState != FlowState::Running)
    {
        return false;
    }
    auto scene = CreateScene(id);
    if (!scene)
    {
        return false;
    }
    // F9 と同様にシーンの初期化前に直接開始を指定する。
    if (!phase.empty())
    {
        scene->mEntryPhase = phase;
        scene->mDirectPhaseStart = true;
    }
    SetInitialScene(std::move(scene));
    return true;
}

bool GameFlow::RequestChange(const std::string& id)
{
    if (!CanRequestChange())
    {
        return false;
    }
    auto scene = CreateScene(id);
    if (!scene)
    {
        return false;
    }
    RequestChange(std::move(scene));
    return true;
}

void GameFlow::Shutdown()
{
    if (mState == FlowState::Stopped)
    {
        return;
    }

    // 終了フックが呼ばれる前に状態を確定し、新しい遷移要求を止める。
    mState = FlowState::Stopped;
    mSceneEvents.Emit(SceneEvent::Shutdown);
    mPendingScene.reset();
    ClosePauseMenu();
    mPauseHandler = {};
    UnloadCurrentScene();

    // Application がフォント・描画系を終了する前に、設定や生成関数の保持する資源を解放する。
    mPauseDesc = {};
    mScenes.clear();

    SetFade(0.0f);
}

void GameFlow::SetFade(float alpha)
{
    mFadeAlpha = std::clamp(alpha, 0.f, 1.f);
    if (auto* renderer = mApp->GetRenderer())
    {
        renderer->SetFade(mFadeAlpha);
    }
}

void GameFlow::SetInitialScene(std::unique_ptr<IScene> scene)
{
    if (!scene || mCurrentScene || mState != FlowState::Running)
    {
        return;
    }

    SetFade(1.0f);
    EnterScene(std::move(scene));
}

void GameFlow::EnterScene(std::unique_ptr<IScene> scene)
{
    // 初回起動と通常のシーン切り替えに共通の入口。Init 内からもイベント発行と遷移要求ができるようにする。
    mCurrentScene = std::move(scene);
    mCurrentScene->mFlow = this;
    mCurrentScene->mEvents = mBus;
    auto node = mCurrentScene->mRegistered ? mDefinition.scenes.find(mCurrentScene->mSceneID) : mDefinition.scenes.end();
    mRouteCounts.assign(node == mDefinition.scenes.end() ? 0 : node->second.routes.size(), 0);
    mCurrentScene->SetRequestChange(
        [this](std::unique_ptr<IScene> next)
        {
            this->RequestChange(std::move(next));
        }
    );

    // 構築中の遷移要求はフェードインが終わるまで予約する。
    mState = FlowState::FadeIn;
    mCurrentScene->Init(mCtx);
}

void GameFlow::RequestChange(std::unique_ptr<IScene> next)
{
    if (!next || !CanRequestChange())
    {
        return;
    }

    // UI の選択コールバックやシーン構築中からも呼ばれる。
    // ここでは予約に徹し、フェードとシーンの差し替えは Update() で進める。
    const bool first = !mPendingScene;
    mPendingScene = std::move(next);
    if (first)
    {
        mSceneEvents.Emit(SceneEvent::ChangeAccepted);
    }
}

void GameFlow::UnloadCurrentScene()
{
    if (!mCurrentScene)
    {
        return;
    }

    // 終了するシーンから次の遷移を要求できないよう、先にフックを外す。
    // 描画が旧シーンのリソースを使用し終えてから、Actor の破棄を予約する。
    mCurrentScene->mFlow = nullptr;
    mCurrentScene->SetRequestChange({});
    WaitRendererIdleSafe(mApp);
    mPauseMenu = nullptr; // ポーズ画面も Scene の Actor として破棄される。
    mCurrentScene->Unload();
    mCurrentScene.reset();
    // ゲーム終了時にも、旧シーンが発行した Game 宛ての退出通知を届ける。
    mBus->Dispatch();
}

void GameFlow::ProcessInput(const InputState& input)
{
    if (!IsSceneReady())
    {
        return;
    }
    // ポーズメニューの開閉（Scene には流さない）
    if (input.Pressed(mPauseDesc.toggleButton) && TogglePauseMenu())
    {
        return;
    }
    // Modal な UI（メッセージ / メニュー等）が入力を占有している間はシーンに流さない
    if (auto* ui = mApp->GetUIStack(); ui && ui->IsInputCaptured())
    {
        return;
    }
    mCurrentScene->ProcessInput(input);
}

// ゲームの進行状態を確認し、現在のシーンの更新と要求されたシーン切り替えを処理する。
void GameFlow::Update(float deltaTime)
{
    switch (mState)
    {
        case FlowState::Running:
            if (mPendingScene)
            {
                if (mCurrentScene)
                {
                    mCurrentScene->CloseMenus();
                    mCurrentScene->UpdateHud();
                }
                ClosePauseMenu();
                mState = FlowState::FadeOut;
                break;
            }

            if (mCurrentScene)
            {
                mCurrentScene->Tick(deltaTime);
            }
            break;

        case FlowState::FadeOut:
            mFadeAlpha += deltaTime / mFadeOutSec;
            if (mFadeAlpha >= 1.0f)
            {
                mFadeAlpha = 1.0f;
                mState = FlowState::SwitchScene;
            }
            SetFade(mFadeAlpha);
            break;

        case FlowState::SwitchScene:
            // このフレームは旧シーンの終了だけを行う。UpdateGame() の後に
            // Application が Dead Actor を破棄し、旧コライダーも登録解除される。
            // 次のフレームまで暗転を維持し、新旧コライダーの混在を防ぐ。
            UnloadCurrentScene();
            mState = FlowState::LoadScene;
            break;

        case FlowState::LoadScene:
            EnterScene(std::move(mPendingScene));
            break;

        case FlowState::FadeIn:
            // 起動直後はここから始まる。フェード中は ProcessInput が入力を遮り、Tick も呼ばない。
            mFadeAlpha -= deltaTime / mFadeInSec;
            if (mFadeAlpha <= 0.0f)
            {
                mFadeAlpha = 0.0f;
                mState = FlowState::Running;
                // 初期化中に次の遷移が予約された場合は Ready を送らず、次の更新でフェードアウトに進む。
                if (IsSceneReady())
                {
                    mSceneEvents.Emit(SceneEvent::Ready);
                }
            }
            SetFade(mFadeAlpha);
            break;

        case FlowState::Stopped:
            break;
    }
}

//============================================================
// ポーズメニュー
//============================================================
bool GameFlow::EnablePauseMenu(const PauseMenuDesc& desc, MenuHandler handler)
{
    if (mState == FlowState::Stopped || IsPauseMenuOpen() ||
        (!desc.menuId.empty() && !DefinitionPaths::ValidId(desc.menuId)) ||
        (!desc.items.empty() && !ValidMenuItems(desc.items)) ||
        (!handler && std::ranges::any_of(desc.items, [](const auto& item) {
            return item.action == MenuActionType::EmitEvent;
        })))
    {
        return false;
    }
    if (mPauseMenu)
    {
        mPauseMenu->DestroyActor();
        mPauseMenu = nullptr;
    }
    mPauseDesc = desc;
    mPauseHandler = std::move(handler);
    mPauseEnabled = true;
    return true;
}

bool GameFlow::IsPauseMenuOpen() const
{
    return mPauseMenu && mPauseMenu->IsOpen();
}

void GameFlow::ClosePauseMenu()
{
    if (IsPauseMenuOpen())
    {
        mPauseMenu->Hide();
    }
}

bool GameFlow::TogglePauseMenu()
{
    if (!IsSceneReady() || !mPauseEnabled)
    {
        return false;
    }

    auto* ui = mApp->GetUIStack();

    // 開いている（かつ一番上にいる）ならもう一度押して再開
    // ・確認ダイアログ等が上に重なっている間は閉じない
    if (IsPauseMenuOpen())
    {
        if (ui && ui->GetTop() == mPauseMenu)
        {
            ClosePauseMenu();
            return true;
        }
        return false;
    }

    // 他の UI が入力を占有している間（会話中など）や、ポーズ禁止の Scene では開かない
    if (ui && (ui->IsInputCaptured() || ui->HasActiveModal() || ui->IsGamePaused()))
    {
        return false;
    }
    if (!mCurrentScene->AllowsPause())
    {
        return false;
    }

    OpenPauseMenu();
    return true;
}

void GameFlow::OpenPauseMenu()
{
    if (!mPauseMenu)
    {
        auto list = mPauseDesc.list;
        list.pauseGame = true;
        list.allowCancel = true;
        mPauseMenu = mCurrentScene->CreateActor<ChoiceListActor>(list);
    }

    // 再開 → Scene の項目 → ゲーム全体の項目
    std::vector<MenuAction> items;
    items.push_back({ mPauseDesc.resumeText, nullptr, true });

    if (mCurrentScene)
    {
        for (auto& item : mCurrentScene->GetPauseMenuItems())
        {
            items.push_back(std::move(item));
        }
    }
    for (auto& item : mCurrentScene->PauseActions(mPauseDesc.menuId))
    {
        items.push_back(std::move(item));
    }
    for (const auto& item : mPauseDesc.items)
    {
        items.push_back(mCurrentScene->BindMenuAction(item, "pause", true, mPauseHandler));
    }

    if (mPauseDesc.restart && mCurrentScene && mCurrentScene->mRegistered)
    {
        items.push_back({mPauseDesc.restartText, [this] { RequestRestart(); }});
    }
    if (!mPauseDesc.titleScene.empty() && HasScene(mPauseDesc.titleScene))
    {
        items.push_back({mPauseDesc.titleText, [this] { RequestChange(mPauseDesc.titleScene); }});
    }

    detail::ShowMenuActions(*mPauseMenu, std::move(items));
}

} // namespace toy::kit
