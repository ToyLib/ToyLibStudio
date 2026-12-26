#include "KitSpawn/SpawnDifficultyJson.h"
#include "KitCore/ProjectDefaultsJson.h"
#include "KitScene/SceneAudioDocument.h"
#include "KitScenario/ScenarioCatalog.h"
#include "KitPhase/PhaseJson.h"
#include "KitCore/DefinitionPaths.h"
#include "KitEvent/EventDocument.h"
#include "Environment/TimeOfDaySystem.h"
#include "Environment/EnvironmentSystem.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/CameraManager.h"
#include "KitCore/GameFlow.h"
#include "KitEvent/StandardEvents.h"
#include "KitCore/ProjectPaths.h"
#include "KitScenario/DialogueController.h"
#include "UI/UIStack.h"
#include "UI/ConfirmDialogActor.h"
#include "Asset/AssetManager.h"
#include "KitPrefab/Prefab.h"
#include <algorithm>
#include <filesystem>

namespace toy::kit {

IScene::IScene() = default;

const ProjectDefaults& IScene::Defaults() const
{
    if (mFlow) return mFlow->Defaults();
    if (!mStandaloneDefaults) throw std::logic_error("Scene is not initialized");
    return *mStandaloneDefaults;
}

void IScene::SyncPlayerDialogue()
{
    bool playing = false;
    for (const auto& entry : mDialogues)
    {
        if (entry.second->IsPlaying())
        {
            playing = true;
            break;
        }
    }
    if (auto* player = PlayerRuntime())
    {
        player->SetDialogue(playing);
    }
}

void IScene::Tick(float deltaTime)
{
    SyncPlayerDialogue();
    const auto* ui = mApp->GetUIStack();
    const bool paused = ui && ui->IsGamePaused();
    if (!paused)
    {
        mPostEffect.Update(deltaTime);
    }

    // Environment.json の粒子は天候と同じ時間で進める。攻撃などの一時エフェクトは停止する。
    if (mEnvironment)
    {
        mEnvironment->Runtime().Update(ui ? ui->EnvironmentDeltaTime(deltaTime) : deltaTime);
    }
    if (paused)
    {
        UpdatePaused(deltaTime);
        mEvents->Dispatch();
        mCharacters.SyncPhase();
        UpdateHud();
        return;
    }
    UpdateParticles(deltaTime);
    mCharacters.UpdatePlayer(deltaTime);
    if (auto scenario = mPhases.AdvanceScenario(deltaTime))
    {
        if (mPhaseScenarioPlayer) mPhaseScenarioPlayer(*scenario);
        else toy::LogError("Scene %s: missing PhaseStart player for %s", GetSceneID(), scenario->c_str());
    }
    Update(deltaTime);
    mCharacters.Update(deltaTime);
    mEvents->Dispatch();
    mCharacters.SyncPhase();
    mStage.FollowBoundaryPlayer(mCharacters.Player());
    mHud.UpdateValues();
    UpdateHud();
}

IScene::~IScene()
{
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
    const std::string id = mRegisteredID.empty() ? GetSceneID() : mRegisteredID;
    if (!mFlow && ctx.app)
    {
        const auto& assets = *ctx.app->GetAssetManager();
        mStandaloneDefaults = std::make_unique<ProjectDefaults>(LoadProjectDefaults(DefinitionPaths(assets)));
        RegisterProjectEvents(mEvents->Registry(), assets);
    }
    mEvents->progress = [this](const Event& event, bool samePhase) {
        if (mFlow && mFlow->mPendingScene) return;
        if (samePhase && mPhases.HandleEvent(event)) return;
        if (mFlow && mFlow->HandleEvent(event)) return;
        OnUnhandledEvent(event);
    };
    mPhases.SetOnTransition([this, id](const std::string& before, const std::string& after) {
        if (!before.empty())
        {
            mEvents->EndPhase();
            EmitSignal(Events::Phase::Exited, {{"sceneId",id},{"phaseId",before}});
        }
        const auto& phase = *mPhases.State();
        const auto* previous = before.empty() ? nullptr : &mPhases.Desc().phases.at(before);
        // 基本設定同士の遷移では、進行中の時計やシナリオによる変更を維持する。
        const bool restoreTime = previous && previous->time && !phase.time;
        const bool restoreWeather = previous && previous->weather && !phase.weather;
        if (phase.time || phase.weather || restoreTime || restoreWeather)
        {
            const auto& base = EnsureEnvironment().Runtime().Settings();
            auto* clock = mApp->GetTimeOfDaySystem();
            if (const auto& time = phase.time)
                clock->TransitionTo(time->hour, time->minute, time->duration);
            else if (restoreTime)
                clock->SetTime(base.time.hour, base.time.minute);

            if (phase.weather || restoreWeather)
                mApp->GetEnvironmentSystem()->SetWeather(phase.weather.value_or(base.weather.type),
                                                         base.weather.intensity);
        }
        EmitSignal(Events::Phase::Entered, {{"sceneId",id},{"phaseId",after}});
    });
    EmitSignal(Events::Scene::Entered, {{"sceneId",id}});
    mApp = ctx.app;
    mPostEffect.Bind(mApp ? mApp->GetRenderer() : nullptr);
    InitScene();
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

namespace {
SpawnDifficultyDesc ResolveDifficulty(const DefinitionPaths& paths, const SceneLayoutDesc* layout,
                                      const std::optional<SpawnDifficultyDesc>& code)
{
    if (code) return *code;
    if (!layout || layout->spawners.empty() || !paths.Enabled()) return {};
    const auto file = paths.Resolve(DefinitionPaths::Difficulty());
    try
    {
        const auto settings = LoadSpawnDifficulty(file);
        if (settings.source) return settings.Selected();
    }
    catch (const std::exception& e)
    {
        toy::LogWarn("[Difficulty] %s: %s", file.string().c_str(), e.what());
    }
    return {};
}
}

//============================================================
// シーンの初期化。配置の検査はキャラクター定義を更新した後に行い、
// HUD の初回表示はウィジェットの生成と会話の登録が済んでから更新する。
//============================================================
void IScene::InitScene()
{
    const auto& assets = *mApp->GetAssetManager();
    const DefinitionPaths paths(assets);
    const auto dir = paths.SceneDirectory(GetSceneID());
    DefineEnvironment();
    if (!mEnvironment && !dir.empty())
    {
        const auto file = dir + DefinitionPaths::EnvironmentFile;
        std::error_code ec;
        if (std::filesystem::exists(paths.Resolve(file), ec))
        {
            LoadEnvironment(file);
        }
    }
    if (!mCodeAudio)
    {
        const auto path = dir.empty() ? std::string{} : paths.Resolve(dir + DefinitionPaths::AudioFile).string();
        mAudioDocument = SceneAudioDocument(path);
        std::error_code ec;
        if (!path.empty() && std::filesystem::exists(path, ec) && !mAudioDocument.Reload())
            toy::LogError("Failed to load scene audio: %s", path.c_str());
        mAudio.Apply(mApp->GetAudioSystem(), mAudioDocument.Settings());
    }
    mLayout.reset();
    mLayoutDocument.reset();
    mLayoutPath.clear();
    mLayoutError.clear();
    RefreshParticles();
    if (!dir.empty() && (!mEnvironment || !mEnvironment->IsCodeDefined()))
    {
        const auto ids = EnvironmentDocument::ListPresets(paths, GetSceneID());
        if (ids.size() > 1) EnsureEnvironment().PreparePresets(ids, mParticles);
    }
    if (paths.Enabled())
    {
        try { mFileScenarios.Load(paths); }
        catch (const std::exception& e) { toy::LogWarn("[Scenarios] %s", e.what()); }
    }
    DefineWorld();
    if (!GetSceneLayoutDesc() && mLayoutError.empty() && !dir.empty())
    {
        ReadLayout(dir);
    }
    const auto difficulty = ResolveDifficulty(paths, GetSceneLayoutDesc(), mCodeDifficulty);
    if (const auto* layout = GetSceneLayoutDesc())
    {
        for (const auto& id : layout->capturePresets)
        {
            try { RegisterSceneCapture(id); }
            catch (const std::exception& e) { toy::LogWarn("[Scene] %s", e.what()); }
        }
        ApplyLayout();
        mPostEffect.SetSettings(layout->postEffect);
        if (const auto& camera = layout->fixedCamera) UseFixedCamera(camera->eye, camera->target);
    }
    RefreshCharacters();
    SceneDiagnostics report{*mApp->GetAssetManager()};
    InspectLayout(report, nullptr);
    mLayoutBlocked = report.layoutBlocked;
    for (const auto& issue : report.issues)
    {
        toy::LogWarn("[Scene] %s", issue.c_str());
    }
    if (GetSceneLayoutDesc())
    {
        if (const auto& color = GetSceneLayoutDesc()->boundaryColor) CreatePlayAreaBoundary(*color);
        OnLayoutLoaded();
    }
    if (mCodePhases || !dir.empty())
    {
        LoadPhases(mCodePhases ? std::filesystem::path{} : paths.Resolve(dir + DefinitionPaths::PhasesFile));
    }
    SpawnCharacters();
    mStage.FollowBoundaryPlayer(mCharacters.Player());
    if (const auto* layout = GetSceneLayoutDesc())
    {
        mCharacters.PlaceLayout(*layout, difficulty);
        BindCaptureTargets();
    }
    mHud.SetGaugeReader([this](const HudGaugeSource& source, HudGauge& gauge) {
        return ReadPlayerGauge(source, gauge);
    });
    mHud.SetWidgetFactory([this] { return CreateActor<Actor>(); });
    DefineUI();
    BindTalks();
    ReloadHud();
    UpdateHud();
}

//============================================================
// Unload
//============================================================
void IScene::Unload()
{
    const std::string id = mRegisteredID.empty() ? GetSceneID() : mRegisteredID;
    if (mPhases.State())
    {
        mEvents->EndPhase();
        EmitSignal(Events::Phase::Exited, {{"sceneId",id},{"phaseId",mPhases.Current()}});
    }
    mEvents->DispatchPhaseExits();
    EmitSignal(Events::Scene::Exited, {{"sceneId",id}});
    for (auto& [id, dialogue] : mDialogues)
    {
        dialogue->Cancel();
    }
    mPendingTalks.clear();
    if (mResultMenu)
    {
        mResultMenu->Hide();
    }
    mResultMenu = nullptr;
    if (mHudMenu) mHudMenu->Hide();
    if (mHudConfirm) mHudConfirm->Hide();
    mHudMenu = nullptr;
    mHudConfirm = nullptr;
    mHud = {};
    mHudFile.clear();
    mHudLoadIssues.clear();
    mReferences = {};
    mCodeHud.reset();
    mHudSample = nullptr;
    mHudImageActor = nullptr;
    mHudSprites.clear();
    mInteractions.Clear();
    mNPCInteractions.clear();
    mPhaseScenarioPlayer = {};
    if (mPhases.State() && mPhases.State()->time) mApp->GetTimeOfDaySystem()->CancelTransition();
    mPhases = {};
    mCodeDifficulty.reset();
    mCodePhases.reset();
    mCodeScenarios.clear();
    mFileScenarios = {};
    mCharacters.Clear();

    mLayoutPlayerDefault.reset();
    mPlayerRequiresCombat = false;
    mPreviewTargets.clear();
    UnloadScene();
    mConnections.clear();
    mEvents->EndScene();
    mEvents = std::make_shared<EventBus>();
    mDialogues.clear();

    mFixedCamera = {};
    mAudio.Release();
    mCodeAudio = false;
    mAudioDocument = SceneAudioDocument{};
    mStage.Release();
    mPostEffect.Release();
    mEnvironment.reset();
    DestroyAllActors();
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
    mParticles.clear();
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
    scenario.Validate();
    const auto id = scenario.eventID;
    if (!mCodeScenarios.emplace(id, std::move(scenario)).second)
    {
        throw std::invalid_argument("Duplicate scenario eventID: " + id);
    }
}

const ScenarioDesc& IScene::GetScenario(const std::string& eventID) const
{
    if (const auto it = mCodeScenarios.find(eventID); it != mCodeScenarios.end()) return it->second;
    return mFileScenarios.Get(eventID);
}

void IScene::LoadPhases(const std::filesystem::path& file)
{
    if (!mCodePhases && !std::filesystem::exists(file))
    {
        return;
    }
    PhaseDesc document;
    try
    {
        if (mCodePhases)
        {
            document = std::move(*mCodePhases);
            mCodePhases.reset();
        }
        else
        {
            document = ReadPhases(file);
        }
        const auto* layout = GetSceneLayoutDesc();
        std::vector<std::string> spawners, npcs;
        if (layout)
        {
            for (const auto& item : layout->spawners) spawners.push_back(item.id);
            for (const auto& item : layout->npcs) npcs.push_back(item.targetId);
        }
        document.ValidateDependencies(mEvents->Registry(),spawners,npcs,[&](const std::string& id) {
            return GetScenario(id);
        });
        mPhases.Start(std::move(document), std::exchange(mEntryPhase, {}));
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene %s [%s]: %s", GetSceneID(), file.empty() ? "SetPhases" : file.string().c_str(), e.what());
        mLayoutBlocked = true;
        // 設定エラーで全配置が意図せず有効になるのを防ぐ。
        document = {};
        document.initial = "Invalid";
        document.phases.emplace(document.initial, PhaseDefinition{});
        mPhases.Start(std::move(document));
    }
}

bool IScene::SetupStagedDialogue(std::function<void()> onFailure)
{
    const auto* layout = GetSceneLayoutDesc();
    if (!layout || !layout->staging) return false;
    const auto& stage = *layout->staging;
    if (!mCharacters.PlacedNPC(stage.first).Resolve() || !mCharacters.PlacedNPC(stage.second).Resolve() ||
        !UseFixedCamera(stage.eye, stage.target)) return false;

    MessageBoxActor::Desc box;
    box.font = StandardFont(24);
    auto* dialogue = CreateDialogue("MessageBox", box);
    if (!dialogue) return false;
    SetPhaseScenarioPlayer([this, dialogue, stage, onFailure = std::move(onFailure)](const std::string& scenario) {
        // フェーズの再入場で再生成された演者も配置 ID から引き直す。
        if (!dialogue->Play(scenario, {stage.first, mCharacters.PlacedNPC(stage.first)},
                            {stage.second, mCharacters.PlacedNPC(stage.second)}, {}, {.duration = stage.duration}))
        {
            toy::LogError("Scene %s: could not start %s", GetSceneID(), scenario.c_str());
            if (onFailure) onFailure();
        }
    });
    return true;
}

void IScene::RegisterPhaseTalks(const std::string& targetId, Prefab& npc)
{
    for (const auto& [id, phase] : mPhases.Desc().phases)
    {
        for (const auto& talk : phase.events)
        {
            if (talk.startDelay || talk.target != targetId)
            {
                continue;
            }
            RegisterTalk(npc, {
                .scenario = talk.scenario,
                .playerRole = talk.playerRole,
                .npcRole = targetId,
                .radius = talk.radius,
                .prompt = "［" + ButtonLabel(toy::Button::A) + "］" + talk.prompt,
                .available = [this, phaseID = id, grounded = talk.requireGrounded] {
                    auto* player = PlayerRuntime();
                    return mPhases.Current() == phaseID && player && player->GetBody().IsMovable()
                        && (!grounded || player->GetBody().IsGrounded());
                }
            });
        }
    }
}

} // namespace toy::kit
