#include "KitScene/SceneDefinitionResolver.h"
#include "Environment/TimeOfDaySystem.h"
#include "Environment/EnvironmentSystem.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitScene/IScene.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include "KitGameplay/Item/Inventory.h"
#include "KitScene/SceneDiagnostics.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/CameraManager.h"
#include "KitCore/Flow/GameFlow.h"
#include "KitEvent/StandardEvents.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitScenario/Dialogue/DialogueController.h"
#include "UI/UIStack.h"
#include "UI/ConfirmDialogActor.h"
#include "Asset/AssetManager.h"
#include "KitWorld/Prefab/Prefab.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

IScene::IScene(std::string id) : mSceneID(std::move(id))
{
    if (!mSceneID.empty() && !DefinitionPaths::ValidId(mSceneID))
    {
        throw std::invalid_argument("Invalid scene ID: " + mSceneID);
    }
}

const ProjectDefaults& IScene::Defaults() const
{
    if (mFlow)
    {
        return mFlow->Defaults();
    }
    if (!mStandaloneDefaults)
    {
        throw std::logic_error("Scene is not initialized");
    }
    return *mStandaloneDefaults;
}

void IScene::SyncPlayerDialogue()
{
    const bool playing = mDialogue && mDialogue->IsPlaying();
    if (!playing && mDialogueSpeaker.Resolve())
    {
        mCharacters.SetNPCDialogue(mDialogueSpeaker.Resolve(), false);
        mDialogueSpeaker = {};
    }
    if (auto* player = PlayerRuntime())
    {
        player->SetDialogue(playing);
    }
}

ActorHud::Id IScene::ConfigureActorHud(Character& body, const NameBoardDesc& style)
{
    return mActorHud.Track(body, style);
}

void IScene::Tick(float deltaTime)
{
    SyncPlayerDialogue();
    const auto* ui = mApp->GetUIStack();
    const bool paused = ui && ui->IsGamePaused();
    // 通常の Actor 更新が止まると移動量から足音の停止を判定できない。
    if (paused && !mFootstepsPaused)
    {
        mCharacters.StopFootsteps();
    }
    mFootstepsPaused = paused;
    if (!paused)
    {
        if (mFullHint > 0)
        {
            mFullHint -= deltaTime;
        }
        mPostEffect.Update(deltaTime);
    }

    // Environment.json の粒子は天候と同じ時間で進める。攻撃などの一時エフェクトは停止する。
    if (mEnvironment)
    {
        mEnvironment->Runtime().Update(ui ? ui->EnvironmentDeltaTime(deltaTime) : deltaTime);
    }
    UpdatePhaseScreen(ui ? ui->EnvironmentDeltaTime(deltaTime) : deltaTime);
    if (paused)
    {
        UpdatePaused(deltaTime);
        mEvents->Dispatch();
        mPendingInteraction = 0;
        mCharacters.SyncPhase();
        mActorHud.Update();
        UpdateHud();
        return;
    }
    UpdateParticles(deltaTime);
    mCharacters.UpdatePlayer(deltaTime);
    mPhases.UpdateObjectives(deltaTime);
    if (auto scenario = mPhases.AdvanceScenario(deltaTime))
    {
        if (mPhaseScenarioPlayer)
        {
            mPhaseScenarioPlayer(*scenario);
        }
        else
        {
            toy::LogError("Scene %s: missing PhaseStart player for %s", GetSceneID(), scenario->c_str());
        }
    }
    Update(deltaTime);
    mCharacters.Update(deltaTime);
    PlaceDrops();
    mEvents->Dispatch();
    mPendingInteraction = 0;
    mCharacters.SyncPhase();
    mStage.FollowBoundaryPlayer(mCharacters.Player());
    mActorHud.Collect();
    mHud.UpdateValues();
    UpdateHud();
}

const DefinitionPaths& IScene::Paths() const
{
    if (!mResolver)
    {
        throw std::logic_error("Scene is not initialized");
    }
    return mResolver->Paths();
}

IScene::~IScene()
{
    mEditing.Clear();
    mAudio.Release();
    mStage.Release();
    mPostEffect.Release();
    mEnvironment.reset();
}

//============================================================
// Init
//============================================================
void IScene::Init(const SceneContext& ctx)
{
    const std::string id = mSceneID;
    if (!ctx.app)
    {
        throw std::invalid_argument("Scene requires an application");
    }
    const auto& assets = *ctx.app->GetAssetManager();
    auto mounts = assets.PinMounts();
    mResolver = std::make_unique<SceneDefinitionResolver>(DefinitionPaths(assets), id);
    const auto& resolver = *mResolver;
    // 通常起動では StartProject で確定した設定を共有し、単独で開く場合だけここで読み込む。
    if (!mFlow)
    {
        mStandaloneDefaults = std::make_unique<ProjectDefaults>(resolver.StandaloneDefaults(mEvents->Registry()));
    }

    // 初期化中のイベントにも対応できるよう、フェーズ、シーン遷移、作品側の順に処理を委ねる。
    mEvents->progress = [this](const Event& event, bool samePhase, std::source_location location)
    {
        auto history = mFlow ? mFlow->mPhaseHistory.lock() : nullptr;
        auto* decision = history ? &history->Append(mSceneID, event, location).decision : nullptr;
        const bool changing = mFlow && mFlow->mPendingScene;
        const bool enabled = !changing && AllowPhaseProgress();
        if (decision && !enabled)
        {
            decision->status = changing ? PhaseDecision::Status::ChangingScene : PhaseDecision::Status::Disabled;
            decision->state = mPhases.Inspect();
            decision->before = decision->state.values;
        }
        if (changing)
        {
            return;
        }
        if (enabled && mPhases.HandleEvent(event, samePhase, decision))
        {
            return;
        }
        if (mFlow && mFlow->HandleEvent(event))
        {
            return;
        }
        OnUnhandledEvent(event);
    };
    // StartPhases による最初の入場でも呼ばれる。そのときは before が空なので退出処理を省く。
    mPhases.SetOnTransition([this, id](const std::string& before, const std::string& after) {
        if (!before.empty())
        {
            mPendingInteraction = 0;
            mEvents->EndPhase();
            mPendingDrops.clear();
            mCarriers.clear();
            for (const auto& [key, pool] : mDropSources)
            {
                if (auto it = mCollectibles.find(key); it != mCollectibles.end())
                {
                    it->second->Despawn();
                    mCollectibles.erase(it);
                    --mDropProgress.at(pool).available;
                }
                mPlaced.erase(key);
                mPreviewTargets.erase(&mDropPlacements.at(key).position);
                mCollected.erase(key);
            }
            mDropSources.clear();
            mDropPlacements.clear();
            EmitSignal(Events::Phase::Exited, {{"sceneId",id},{"phaseId",before}});
        }
        const auto& phase = *mPhases.State();
        mScreenTime = 0.f;
        mScreenFinished = false;
        if (mScreenBackground)
        {
            mScreenBackground->SetVisible(false);
            mScreenTitle->SetVisible(false);
        }
        mAudio.ApplyPhase(phase.bgm);
        const auto* previous = before.empty() ? nullptr : &mPhases.Desc().phases.at(before);
        // 基本設定同士の遷移では、進行中の時計やシナリオによる変更を維持する。
        const bool restoreTime = previous && previous->time && !phase.time;
        const bool restoreWeather = previous && previous->weather && !phase.weather;
        if (phase.time || phase.weather || restoreTime || restoreWeather)
        {
            const auto& base = EnsureEnvironment().Runtime().Settings();
            auto* clock = mApp->GetTimeOfDaySystem();
            if (const auto& time = phase.time)
            {
                clock->TransitionTo(time->hour, time->minute, time->duration);
            }
            else if (restoreTime)
            {
                clock->SetTime(base.time.hour, base.time.minute);
            }

            if (phase.weather || restoreWeather)
            {
                auto* environment = mApp->GetEnvironmentSystem();
                const auto target = phase.weather.value_or(base.weather.type);
                if (previous)
                {
                    environment->TransitionWeather(target, base.weather.intensity, phase.weatherFadeSec);
                }
                else
                {
                    environment->SetWeather(target, base.weather.intensity);
                }
            }
        }
        EmitSignal(Events::Phase::Entered, {{"sceneId",id},{"phaseId",after}});
    });

    // Entered はシーン構築の開始を示す。フェードイン完了の通知は GameFlow::Update の Ready。
    EmitSignal(Events::Scene::Entered, {{"sceneId",id}});
    mApp = ctx.app;
    mPostEffect.Bind(mApp->GetRenderer());
    InitScene(resolver);
    mActiveMounts = std::move(mounts);
}

void IScene::HoldCutsceneView(std::uint64_t& viewID)
{
    mApp->GetCameraManager()->ReleaseTemporaryView(viewID);
    viewID = 0;
}

void IScene::SetCutsceneActive(bool active)
{
    if (!mApp)
    {
        return;
    }
    auto& cameras = *mApp->GetCameraManager();
    const auto current = cameras.ActiveHandle();
    // 自分が止めたカメラだけを復帰し、途中で選択が変わった場合は旧カメラに触れない。
    if (mPausedCamera.id && (!active || current.id != mPausedCamera.id))
    {
        if (auto* paused = cameras.Resolve(mPausedCamera); paused && current.id == mPausedCamera.id)
        {
            paused->SetIsEnabled(true);
        }
        mPausedCamera = {};
    }
    if (active && !mPausedCamera.id)
    {
        if (auto* camera = cameras.GetActiveCamera(); camera && camera->GetIsEnabled())
        {
            mPausedCamera = current;
            camera->SetIsEnabled(false);
        }
    }
}

bool IScene::UseFixedCamera(const Vector3& eye, const Vector3& target)
{
    if ((eye - target).IsZero())
    {
        return false;
    }
    auto& cameras = *mApp->GetCameraManager();
    auto* fixed = dynamic_cast<FixedCameraComponent*>(cameras.Resolve(mFixedCamera));
    if (!fixed)
    {
        fixed = CreateActor<Actor>()->CreateComponent<FixedCameraComponent>();
        mFixedCamera = fixed->Handle();
    }
    if (auto* player = dynamic_cast<Character*>(mCharacters.Player()))
    {
        player->SetAutoCamera(false);
    }
    fixed->LookAt(eye, target);
    cameras.Activate(mFixedCamera);
    return true;
}

bool IScene::UseFixedCamera(const std::string& eyeID, const std::string& targetID)
{
    const auto* eye = FindMarker(eyeID);
    const auto* target = FindMarker(targetID);
    return eye && target && UseFixedCamera(eye->position, target->position);
}

void IScene::InitEnvironment(const SceneDefinitionResolver& resolver)
{
    BindParticles(std::make_shared<const ParticleCatalog>(resolver.Particles(mReferences)));
    // 作品側で環境と音声を個別に設定できる。指定されなかった側はファイルから補う。
    DefineEnvironment();
    if (!mEnvironment)
    {
        if (auto document = resolver.Environment())
        {
            mEditing.BindEnvironment(EnsureEnvironment(), std::move(*document));
        }
    }
    if (!mCodeAudio)
    {
        mEditing.BindAudio(resolver.Audio());
    }
    if (!mEnvironment || !mEnvironment->IsCodeDefined())
    {
        auto presets = resolver.EnvironmentPresets();
        if (!presets.empty())
        {
            mEditing.InstallPresets(std::move(presets));
        }
    }
}

bool IScene::ReloadDefinitions(SceneReloadScope scope)
{
    if (!mApp || !mResolver)
    {
        return false;
    }
    switch (scope)
    {
    case SceneReloadScope::Menus:
        try { LoadMenus(mMenuRoots, &mHud.Layout()); return true; }
        catch (const std::exception& e) { toy::LogWarn("Reload menus: %s", e.what()); return false; }
    case SceneReloadScope::SpawnAssets:
        ReloadSpawnAssets();
        return true;
    case SceneReloadScope::Hud:
        return ApplyHud(*mResolver);
    case SceneReloadScope::Audio:
        return mEditing.ReloadAudioDocument();
    case SceneReloadScope::CurrentEnvironment:
        return mEditing.mEnvironment && !mEnvironment->IsCodeDefined() &&
               mEditing.mEnvironment->ReloadCurrentPreset();
    }
    return false;
}

void IScene::ReloadSpawnAssets()
{
    // 同じマウントと粒子定義から依存先を解決してから、次の生成に使う登録を入れ替える。
    const auto& resolver = *mResolver;
    SceneLayoutReferences references;
    auto particles = std::make_shared<const ParticleCatalog>(resolver.Particles(references));
    auto objects = ResolveObjects(resolver, *particles, references);
    auto characters = ResolveCharacters(resolver, particles, references);

    references.terrains = std::move(mReferences.terrains);
    mReferences = std::move(references);
    BindParticles(std::move(particles));
    InstallObjects(std::move(objects));
    mCharacters.Install(std::move(characters));
}

ResolvedSceneCharacters IScene::ResolveCharacters(const SceneDefinitionResolver& resolver,
    std::shared_ptr<const ParticleCatalog> particles, SceneLayoutReferences& references)
{
    return resolver.Characters(std::move(particles), references, mCharacters.PlayerDefinitions(),
        [this](const auto& id) { return mCharacters.ManuallyRegistered(id); },
        [this](auto& registry) { ConfigureRuntime(registry); });
}

void IScene::InitWorld(const SceneDefinitionResolver& resolver)
{
    // DefineWorld はファイルの台本を参照し、配置と難易度を上書きできる。
    mDefinitions = {};
    mDefinitions.scenarios = resolver.Scenarios();
    if (std::exchange(mDirectPhaseStart, false))
    {
        PreparePhaseStart(mEntryPhase);
    }
    DefineWorld();
    mEditing.mLayout = resolver.ResolveWorld(mDefinitions, mCodeDifficulty);
    if (const auto* layout = GetSceneLayoutDesc())
    {
        auto assets = resolver.LayoutAssets(*layout, mReferences, mCapturePresets);
        for (auto& capture : assets.captures)
        {
            const auto id = capture.id;
            ConfigureCapture(capture);
            if (capture.id != id)
            {
                throw std::invalid_argument("Cannot rename capture preset: " + id);
            }
            RegisterSceneCapture(std::move(capture));
        }
        if (!layout->staticObjects.empty() || !layout->dropPools.empty())
        {
            InstallObjects(ResolveObjects(resolver, *mParticles, mReferences));
        }
        ApplyLayout(assets.terrains);
        mPostEffect.SetSettings(layout->postEffect);
        if (const auto& camera = layout->fixedCamera)
        {
            UseFixedCamera(camera->eye, camera->target);
        }
    }
    // 配置の検査に必要なキャラクター定義を先に揃える。個体の生成は InitScene に戻ってから行う。
    mCharacters.Install(ResolveCharacters(resolver, mParticles, mReferences));
    SceneDiagnostics report{Paths()};
    InspectLayout(report, nullptr);
    mLayoutBlocked = report.layoutBlocked;
    for (const auto& issue : report.issues)
    {
        toy::LogWarn("[Scene] %s", issue.c_str());
    }
    if (GetSceneLayoutDesc())
    {
        if (const auto& color = GetSceneLayoutDesc()->boundaryColor)
        {
            CreatePlayAreaBoundary(*color);
        }
        OnLayoutLoaded();
    }
}

void IScene::InitScene(const SceneDefinitionResolver& resolver)
{
    // 作品側の初期化フックを呼ぶ順序はここで決まる。環境と粒子を用意してから地形や配置を構築する。
    InitEnvironment(resolver);
    InitWorld(resolver);
    // OnLayoutLoaded までに登録されたフェーズと台本を優先する。
    StartPhases(resolver);

    // 開始フェーズが決まってから作品側でプレイヤーなどを生成し、続いてレイアウトの配置を反映する。
    SpawnCharacters();
    mStage.FollowBoundaryPlayer(mCharacters.Player());
    if (const auto* layout = GetSceneLayoutDesc())
    {
        mCharacters.PlaceLayout(*layout, mDefinitions.difficulty);
        BindCaptureTargets();
    }

    OnCharactersPlaced();

    // DefineUI から生成済みのキャラクターを参照できるようにし、HUD の読み込み前に部品の生成方法を設定する。
    mHud.SetGaugeReader([this](const HudGaugeSource& source, HudGauge& gauge) {
        return ReadPlayerGauge(source, gauge);
    });
    mHud.SetWidgetFactory([this] { return CreateActor<Actor>(); });
    mHud.syncActorHud = [this](const HudLayoutDesc& hud)
    {
        // Designer から直接プレビューする場合も適用前に検査する。
        ValidateNameBoardFonts(hud.nameBoards);
        mActorHud.SetLockOnMarkers(hud.lockOnMarkers, *mApp->GetAssetManager());
        mActorHud.SetNameBoards(hud.nameBoards, mSceneID);
    };
    mHud.syncStandardHud = [this](const HudLayoutDesc& hud) { SyncStandardHud(hud); };
    DefineUI();
    for (const auto& [id, phase] : mPhases.Desc().phases)
    {
        for (const auto& slot : phase.events)
        {
            if (!slot.startDelay)
            {
                RegisterScenarioSlot(slot, id);
            }
        }
    }
    // フェードイン中は Tick が走らないため、初回描画に必要な値はここで反映する。
    mActorHud.Update();
    ApplyHud(resolver);
    UpdateHud();
}

//============================================================
// Unload
//============================================================
void IScene::Unload()
{
    const std::string id = mSceneID;
    if (mPhases.State())
    {
        mEvents->EndPhase();
        EmitSignal(Events::Phase::Exited, {{"sceneId",id},{"phaseId",mPhases.Current()}});
    }
    mEvents->DispatchPhaseExits();
    EmitSignal(Events::Scene::Exited, {{"sceneId",id}});
    if (mDialogue)
    {
        mDialogue->Cancel();
    }
    mPendingInteraction = 0;
    if (mResultMenu)
    {
        mResultMenu->Hide();
    }
    mResultMenu = nullptr;
    CloseMenus();
    mMenus.clear();
    mMenuRoots.clear();
    mMenuProviders.clear();
    mMenuConfirm = nullptr;
    mActorHud.Clear();
    mHud = {};
    mHudFile.clear();
    mHudLoadIssues.clear();
    mReferences = {};
    mCodeHud.reset();
    mHudSample = nullptr;
    mHudImageActor = nullptr;
    mHudSprites.clear();
    mInteractions.Clear();
    mStaticBodies.clear();
    mCollectibles.clear();
    mInventory.reset();
    mFullHint = 0;
    mCollected.clear();
    mCarriers.clear();
    mPendingDrops.clear();
    mDropPlacements.clear();
    mDropSources.clear();
    mDropProgress.clear();
    mDropFailed = false;
    mNPCInteractions.clear();
    mPhaseScenarioPlayer = {};
    mScreenBackground = nullptr;
    mScreenTitle = nullptr;
    if (mPhases.State() && mPhases.State()->time)
    {
        mApp->GetTimeOfDaySystem()->CancelTransition();
    }
    mPhases = {};
    mCodeDifficulty.reset();
    mCodePhases.reset();
    mCodeScenarios = {};
    mCharacters.Clear();
    mRenderedObjects.clear();
    mMeshRendering = {};

    mLayoutPlayerDefault.reset();
    mPlayerRequiresCombat = false;
    mPlaced.clear();
    mPreviewTargets.clear();
    UnloadScene();
    SetCutsceneActive(false);
    mConnections.clear();
    mEvents->EndScene();
    mEvents = std::make_shared<EventBus>();
    mNeedsDialogueBox = false;
    mDialogue.reset();
    mDialogueSpeaker = {};
    mDialogueVisibleInLayout = false;

    mFixedCamera = {};
    mAudio.Release();
    mCodeAudio = false;
    mEditing.Clear();
    mStage.Release();
    mPostEffect.Release();
    mEnvironment.reset();
    DestroyAllActors();
    mDefinitions = {};
    mResolver.reset();
    mActiveMounts.reset();
    mApp = nullptr;
}

//============================================================
// DestroyAllActors
//============================================================
void IScene::DestroyAllActors()
{
    for (const auto& handle : mActors)
    {
        if (auto* actor = handle.Resolve())
        {
            actor->DestroyActor();
        }
    }
    mTimedParticles.clear();
    mParticleFactories.clear();
    mParticles = std::make_shared<const ParticleCatalog>();
    ClearAutomaticObjects();
    mCaptures.clear();
    for (const auto& [id, handle] : mHudCaptures)
    {
        if (auto* actor = handle.Resolve())
        {
            actor->DestroyActor();
        }
    }
    mHudCaptures.clear();
    for (const auto& [id, data] : mCapturePresets)
    {
        mStaticFactories.erase("Capture/" + id);
    }
    mCapturePresets.clear();
    mActors.clear();
}

void IScene::SetPhases(PhaseDesc phases)
{
    mCodePhases = std::move(phases);
}

void IScene::RegisterScenario(ScenarioDesc scenario)
{
    mCodeScenarios.Register(std::move(scenario));
}

const ScenarioDesc& IScene::GetScenario(const std::string& eventID) const
{
    if (mCodeScenarios.Contains(eventID))
    {
        return mCodeScenarios.Get(eventID);
    }
    return mDefinitions.scenarios.Get(eventID);
}

void IScene::StartPhases(const SceneDefinitionResolver& resolver)
{
    try
    {
        auto phases = resolver.Phases(std::exchange(mCodePhases, {}), GetSceneLayoutDesc(),
            mEvents->Registry(), [this](const std::string& id) { return GetScenario(id); });
        if (!phases && GetSceneLayoutDesc() && !GetSceneLayoutDesc()->dropPools.empty())
        {
            throw std::invalid_argument("Drop pools require a phase definition");
        }
        if (phases)
        {
            if (const auto* layout = GetSceneLayoutDesc())
            {
                auto placements = mCharacters.Interactions(*layout);
                std::map<std::string, std::string> objectTypes;
                for (const auto& item : layout->staticObjects)
                {
                    if (auto it = mObjectInteractions.find(item.type); it != mObjectInteractions.end())
                    {
                        objectTypes.emplace(item.type, item.type);
                        objectTypes.emplace(item.targetId, item.type);
                        placements.emplace(item.type, it->second);
                        placements.emplace(item.targetId, it->second);
                    }
                }
                for (const auto& pool : layout->dropPools)
                {
                    const auto& spec = mObjectInteractions.at(pool.object);
                    if (!mInventory || !mInventory->Catalog().Find(spec.itemId))
                    {
                        throw std::invalid_argument("Unknown drop item: " + spec.itemId);
                    }
                    placements.emplace(pool.object, spec);
                    objectTypes.emplace(pool.object, pool.object);
                }
                ValidateDropPhases(*phases, layout->dropPools, placements);
                phases->ValidateInteractions(placements, objectTypes, [this](const auto& id) {
                    return GetScenario(id).eventID == id;
                });
            }
            mPhases.Start(std::move(*phases), std::exchange(mEntryPhase, {}), mEvents->Registry().ProgressUpdates());
        }
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene %s [Phases]: %s", GetSceneID(), e.what());
        mLayoutBlocked = true;
        // 設定エラーで全配置が意図せず有効になるのを防ぐ。
        PhaseDesc document;
        document.initial = "Invalid";
        document.phases.emplace(document.initial, PhaseDefinition{});
        mPhases.Start(std::move(document));
    }
}

std::function<bool(const std::string&)> IScene::PrepareStagedDialogue()
{
    const auto* layout = GetSceneLayoutDesc();
    if (LayoutBlocked() || !layout || !layout->staging)
    {
        return {};
    }
    const auto& stage = *layout->staging;
    // Designer から単独会話のフェーズを直接開始した場合も、その場の配役だけを要求する。
    const auto* initial = Phases().State();
    const bool needsFirst = !initial || initial->Present(stage.first);
    const bool needsSecond = !initial || initial->Present(stage.second);
    if ((needsFirst && !mCharacters.PlacedNPC(stage.first).Resolve()) ||
        (needsSecond && !mCharacters.PlacedNPC(stage.second).Resolve()) ||
        !UseFixedCamera(stage.eye, stage.target))
    {
        return {};
    }

    mNeedsDialogueBox = true;
    return [this, stage](const std::string& scenario)
    {
        // フェーズの再入場で再生成された演者も配置 ID から引き直す。
        const DialogueActor first{stage.first, mCharacters.PlacedNPC(stage.first)};
        const DialogueActor second{stage.second, mCharacters.PlacedNPC(stage.second)};
        const auto* phase = Phases().State();
        const bool solo = phase && phase->Present(stage.first) != phase->Present(stage.second);
        auto* dialogue = Dialogue();
        const bool started = dialogue && (solo
            ? dialogue->PlaySolo(scenario, phase->Present(stage.first) ? first : second)
            : dialogue->Play(scenario, first, second, {}, {.duration = stage.duration}));
        if (!started)
        {
            toy::LogError("Scene %s: could not start %s", GetSceneID(), scenario.c_str());
        }
        return started;
    };
}

bool IScene::SetupStagedDialogue(std::function<void()> onFailure)
{
    auto play = PrepareStagedDialogue();
    if (!play)
    {
        return false;
    }
    SetPhaseScenarioPlayer([play = std::move(play), onFailure = std::move(onFailure)](const std::string& scenario)
    {
        if (!play(scenario) && onFailure)
        {
            onFailure();
        }
    });
    return true;
}

} // namespace toy::kit
