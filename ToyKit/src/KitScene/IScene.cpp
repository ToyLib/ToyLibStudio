#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/CameraManager.h"
#include "RuntimeSceneDirectory.h"
#include "KitCore/GameFlow.h"
#include "KitScenario/DialogueController.h"
#include "UI/UIStack.h"
#include "Asset/AssetManager.h"
#include "KitPrefab/Prefab.h"
#include <algorithm>
#include <filesystem>

namespace toy::kit {

IScene::IScene() = default;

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
        mEnvironment->Update(ui ? ui->EnvironmentDeltaTime(deltaTime) : deltaTime);
    }
    if (paused)
    {
        UpdatePaused(deltaTime);
        UpdateHud();
        return;
    }
    UpdateParticles(deltaTime);
    mCharacters.UpdatePlayer(deltaTime);
    Update(deltaTime);
    mCharacters.Update(deltaTime);
    mEvents->Dispatch();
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

//============================================================
// シーンの初期化。配置の検査はキャラクター定義を更新した後に行い、
// HUD の初回表示はウィジェットの生成と会話の登録が済んでから更新する。
//============================================================
void IScene::InitScene()
{
    const auto& assets = *mApp->GetAssetManager();
    const auto dir = detail::RuntimeSceneDirectory(assets, GetSceneID());
    DefineEnvironment();
    if (!mEnvironment && !dir.empty())
    {
        const auto file = dir + "Environment.json";
        std::error_code ec;
        if (std::filesystem::exists(mApp->GetAssetManager()->ResolveLogicalPath(file), ec))
        {
            LoadEnvironment(file);
        }
    }
    if (!mAudio.IsCodeDefined())
    {
        const auto path = dir.empty() ? std::string{} : mApp->GetAssetManager()->ResolveLogicalPath(dir + "Audio.json").string();
        mAudio.Init(mApp->GetAudioSystem(), path);
    }
    mLayout.reset();
    mLayoutDocument.reset();
    mLayoutPath.clear();
    mLayoutError.clear();
    DefineWorld();
    if (!GetSceneLayoutDesc() && mLayoutError.empty() && !dir.empty())
    {
        ReadLayout(dir);
    }
    if (const auto* layout = GetSceneLayoutDesc())
    {
        ApplyLayout();
        mPostEffect.SetSettings(layout->postEffect);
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
        OnLayoutLoaded();
    }
    if (!dir.empty())
    {
        LoadPhases(assets.ResolveLogicalPath(dir + "Phases.json"));
    }
    SpawnCharacters();
    mStage.FollowBoundaryPlayer(mCharacters.Player());
    if (const auto* layout = GetSceneLayoutDesc())
    {
        mCharacters.PlaceLayout(*layout);
        BindCaptureTargets();
    }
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
    mHud = {};
    mCodeHud.reset();
    mHudSample = nullptr;
    mHudImageActor = nullptr;
    mHudSprites.clear();
    mInteractions.Clear();
    mNPCInteractions.clear();
    mPhases = {};
    mDeferredNPCs.clear();
    mEnemySpawning = true;
    mCharacters.Clear();
    mEvents = std::make_shared<EventRouter>();
    mLayoutPlayerDefault.reset();
    mPlayerRequiresCombat = false;
    mPreviewTargets.clear();
    UnloadScene();
    mDialogues.clear();

    mFixedCamera = {};
    mAudio.Release();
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

void IScene::LoadPhases(const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file))
    {
        return;
    }
    PhaseDocument document;
    try
    {
        document = ReadPhases(file);
        const auto* layout = GetSceneLayoutDesc();
        auto checkNPC = [layout](const std::string& type) {
            if (!layout || std::none_of(layout->npcs.begin(), layout->npcs.end(),
                    [&](const auto& item) { return item.type == type; }))
            {
                throw std::invalid_argument("unknown layout NPC: " + type);
            }
        };
        for (const auto& type : document.deferredNPCs)
        {
            checkNPC(type);
        }
        for (const auto& [id, phase] : document.phases)
        {
            for (const auto& talk : phase.events)
            {
                checkNPC(talk.target);
            }
        }
    }
    catch (const std::exception& e)
    {
        toy::LogError("%s: %s", file.string().c_str(), e.what());
        mLayoutBlocked = true;
        return;
    }
    for (const auto& type : document.deferredNPCs)
    {
        mDeferredNPCs.try_emplace(type);
    }
    mPhases.Start(std::move(document), [this](const auto& action) { ExecutePhaseAction(action); });
}

void IScene::ExecutePhaseAction(const PhaseAction& action)
{
    if (action.kind != PhaseAction::Kind::SpawnNPC)
    {
        mEnemySpawning = action.kind == PhaseAction::Kind::StartSpawner;
        return;
    }
    // 初期フェーズなら保留を解除して後続の通常配置に任せる。以降は一度だけ配置する。
    auto pending = mDeferredNPCs.extract(action.target);
    if (!pending.empty() && !pending.mapped().empty())
    {
        mCharacters.PlaceNPCs(pending.mapped());
        BindTalks();
    }
}

void IScene::RegisterPhaseTalks(const std::string& type, Prefab& npc)
{
    for (const auto& [id, phase] : mPhases.Document().phases)
    {
        for (const auto& talk : phase.events)
        {
            if (talk.target != type)
            {
                continue;
            }
            RegisterTalk(npc, {
                .scenario = talk.scenario,
                .playerRole = talk.playerRole,
                .npcRole = type,
                .radius = talk.radius,
                .prompt = "［" + ButtonLabel(toy::Button::A) + "］" + talk.prompt,
                .available = [this, phaseID = id, grounded = talk.requireGrounded] {
                    auto* player = PlayerRuntime();
                    return mPhases.Current() == phaseID && player && player->GetBody().IsMovable()
                        && (!grounded || player->GetBody().IsGrounded());
                },
                .onEnd = [this](const std::string& signal) { EmitSignal(signal); }
            });
        }
    }
}

} // namespace toy::kit
