#include "Utils/Log.h"
#include "KitCore/GameFlow.h"
#include "KitCore/DefinitionPaths.h"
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
    if (mCurrentScene || mState != FlowState::Running)
    {
        return false;
    }
    definition.Validate(&mBus->Registry());
    for (const auto& [id, node] : definition.scenes)
    {
        if (!HasScene(id))
        {
            throw std::runtime_error("Unregistered flow scene: " + id);
        }
    }
    mDefinition = std::move(definition);
    if (SetInitialScene(mDefinition.initial))
    {
        return true;
    }
    mDefinition = {};
    return false;
}

bool GameFlow::HandleEvent(const Event& event)
{
    if (!mCurrentScene || !mCurrentScene->mRegistered || mPendingScene || !ReachesSceneTransitions(event.scope)) return false;
    auto it = mDefinition.scenes.find(mCurrentScene->mSceneID);
    if (it == mDefinition.scenes.end()) return false;
    const auto& routes = it->second.routes;
    for (size_t i = 0; i < routes.size(); ++i)
        if (routes[i].when.Advance(event, mRouteCounts[i])) return RequestChange(routes[i].target);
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

bool GameFlow::RequestPhaseStart(const std::string& id, const std::string& phase)
{
    if (!IsSceneReady() || phase.empty()) return false;
    auto scene = id.empty() ? mCurrentScene->CreateSceneReload() : CreateScene(id);
    if (!scene) return false;
    scene->mEntryPhase = phase;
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

bool GameFlow::SetInitialScene(const std::string& id)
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
    if (mPauseMenu)
    {
        // Application が所有するため、ここでは入力を外して破棄を予約する。
        mPauseMenu->DestroyActor();
        mPauseMenu = nullptr;
    }

    UnloadCurrentScene();

    // Application がフォント・描画系を終了する前に、設定や生成関数の保持する資源を解放する。
    mPauseDesc = {};
    mScenes.clear();

    mFadeAlpha = 0.0f;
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

    mCurrentScene = std::move(scene);
    AttachSceneHooks(mCurrentScene.get());

    // 構築フック内から遷移を要求しても、最初のフェードインが終わるまで予約を保持する。
    mFadeAlpha = 1.0f;
    mState = FlowState::FadeIn;
    if (auto* renderer = mApp->GetRenderer())
    {
        renderer->SetFade(mFadeAlpha);
    }
    mCurrentScene->Init(mCtx);
}

void GameFlow::AttachSceneHooks(IScene* scene)
{
    if (!scene)
    {
        return;
    }
    
    scene->mFlow = this;
    scene->mEvents = mBus;
    auto node = scene->mRegistered ? mDefinition.scenes.find(scene->mSceneID) : mDefinition.scenes.end();
    mRouteCounts.assign(node == mDefinition.scenes.end() ? 0 : node->second.routes.size(), 0);
    scene->SetRequestChange(
        [this](std::unique_ptr<IScene> next)
        {
            this->RequestChange(std::move(next));
        }
    );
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
            if (auto* renderer = mApp->GetRenderer())
            {
                renderer->SetFade(mFadeAlpha);
            }
            break;

        case FlowState::SwitchScene:
            // このフレームは旧シーンの終了だけを行う。UpdateGame() の後に
            // Application が Dead Actor を破棄し、旧コライダーも登録解除される。
            // 次のフレームまで暗転を維持し、新旧コライダーの混在を防ぐ。
            UnloadCurrentScene();
            mState = FlowState::LoadScene;
            break;

        case FlowState::LoadScene:
            mCurrentScene = std::move(mPendingScene);
            AttachSceneHooks(mCurrentScene.get());

            // フェードインに入ってから構築する。構築中の RequestChange() は
            // 新しい予約として残り、通常状態に戻った後で処理される。
            mState = FlowState::FadeIn;
            mCurrentScene->Init(mCtx);
            break;

        case FlowState::FadeIn:
            mFadeAlpha -= deltaTime / mFadeInSec;
            if (mFadeAlpha <= 0.0f)
            {
                mFadeAlpha = 0.0f;
                mState = FlowState::Running;
                if (IsSceneReady())
                {
                    mSceneEvents.Emit(SceneEvent::Ready);
                }
            }
            if (auto* renderer = mApp->GetRenderer())
            {
                renderer->SetFade(mFadeAlpha);
            }
            break;

        case FlowState::Stopped:
            break;
    }
}

//============================================================
// ポーズメニュー
//============================================================
void GameFlow::EnablePauseMenu(const PauseMenuDesc& desc)
{
    if (mState == FlowState::Stopped)
    {
        return;
    }

    mPauseDesc    = desc;
    mPauseEnabled = true;

    auto listDesc = mPauseDesc.list;
    listDesc.pauseGame   = true;   // ポーズメニューなので常に止める
    listDesc.allowCancel = true;   // B で再開

    // Scene の CreateActor ではなく Application に直接作る（Scene 切り替えで破棄されない）
    if (!mPauseMenu)
    {
        mPauseMenu = mApp->GetActorManager()->Create<toy::ChoiceListActor>(listDesc);
    }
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
    if (!IsSceneReady() || !mPauseEnabled || !mPauseMenu)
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
    if (ui && (ui->IsInputCaptured() || ui->IsGamePaused()))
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

void GameFlow::OpenPauseMenu(int initialIndex)
{
    // 再開 → Scene の項目 → ゲーム全体の項目
    std::vector<PauseMenuItem> items;
    items.push_back({ mPauseDesc.resumeText, nullptr, true });

    if (mCurrentScene)
    {
        for (auto& item : mCurrentScene->GetPauseMenuItems())
        {
            items.push_back(std::move(item));
        }
    }
    for (const auto& item : mPauseDesc.items)
    {
        items.push_back(item);
    }

    if (mPauseDesc.restart && mCurrentScene && mCurrentScene->mRegistered)
    {
        items.push_back({mPauseDesc.restartText, [this] { RequestRestart(); }});
    }
    if (!mPauseDesc.titleScene.empty() && HasScene(mPauseDesc.titleScene))
    {
        items.push_back({mPauseDesc.titleText, [this] { RequestChange(mPauseDesc.titleScene); }});
    }

    std::vector<std::string> labels;
    labels.reserve(items.size());
    for (const auto& item : items)
    {
        labels.push_back(item.label);
    }

    mPauseMenu->Show(labels,
                     [this, items](int index)
                     {
                         const PauseMenuItem& item = items[index];

                         // 決定時にいったん閉じるため、確認画面を重ねる項目はコールバックの前に選択位置を復元する。
                         if (!item.closeMenu)
                         {
                             OpenPauseMenu(index);
                         }
                         if (item.onSelect)
                         {
                             item.onSelect();
                         }
                     },
                     nullptr,   // B：そのまま再開
                     initialIndex);
}

} // namespace toy::kit
