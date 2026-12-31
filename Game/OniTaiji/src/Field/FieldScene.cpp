#include "Camera/CameraManager.h"
#include "Render/IRenderer.h"
#include "../Audio/EventSound.h"
#include "ToyLib.h"
#include "Graphics/Light/PointLightComponent.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/CastActor.h"
#include "KitStudio/AssetReferences.h"
#include "FieldScene.h"

namespace onitaiji {

void FieldScene::HoldCutsceneView(std::uint64_t& viewID)
{
    // 演出カメラを解放しても、次のカットの補間は直前の構図から始める。
    auto* camera = GetApp()->GetCameraManager();
    const auto view = GetApp()->GetRenderer()->GetViewMatrix();
    if (camera->CancelTemporaryView(viewID))
    {
        camera->SetManualView(view);
    }
    viewID = 0;
}

void FieldScene::HideStatus()
{
    for (const auto* id : {"PlayerHP", "PlayerMP", "MagicCooldown", "InumaruHP", "HisuiHP", "SarukichiHP"})
    {
        Hud().ShowGaugeWhen(id, [] { return false; });
    }
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetAlpha(0.f);
    }
}

void FieldScene::PreparePhaseStart(const std::string& phase)
{
    mDirectStart = true;
    mProgress->Clear();
    const std::string_view scene = GetSceneID();
    if (phase == "Revisit")
    {
        mProgress->RecordRiverMemory();
        mProgress->UnlockPeachPowers();
        mProgress->UnlockRevisits();
    }
    int peaches{};
    for (const auto& guardian : kGuardians)
    {
        if (scene == guardian.region && !mProgress->CanRevisit())
        {
            // 加入は師匠との会話が終わった時点で確定する。
            mDefeated = phase == "MasterEvent";
            if (phase != "Exploration")
            {
                mProgress->RecordPeach(guardian.id);
                ++peaches;
            }
            break;
        }
        mProgress->RecordPeach(guardian.id);
        mProgress->Recruits().Recruit(guardian.id);
        ++peaches;
    }
    if (bag)
    {
        bag->Clear();
        if (peaches > 0 && !bag->Add("Peach", peaches))
        {
            toy::LogError("Cannot restore peaches for %s", GetSceneID());
            RequestChange("Title");
            return;
        }
        mSnapshot = *bag;
    }
}

void FieldScene::DefineWorld()
{
    for (const auto& guardian : kGuardians)
    {
        if (guardian.id != Guardian::Inumaru && std::string_view(GetSceneID()) == guardian.region)
        {
            RegisterCast(guardian.companion);
        }
    }
    if (mProgress->CanRevisit() && std::ranges::any_of(kGuardians, [this](const auto& guardian)
        { return std::string_view(GetSceneID()) == guardian.region; }))
    {
        SetInitialPhase("Revisit");
    }
    else if (std::string_view(GetSceneID()) == "Field" && mProgress->HasPeach(Guardian::Inumaru))
    {
        // 取得後は所持者を再配置せず、犬丸戦または師匠との会話から再開する。
        SetInitialPhase(mProgress->Recruits().Has(Guardian::Inumaru) ? "MasterEvent" : "MidBoss");
    }
}

void FieldScene::RegisterCast(const std::string& id, std::function<void(const toy::kit::MotionDesc&)> onLoad,
                              const std::string& castType)
{
    // 仲間の加入状態にかかわらず、追従 AI のない演者として配置する。
    RegisterNPC(castType.empty() ? id : castType, [this, id, onLoad = std::move(onLoad)](
        toy::Application* app, const Vector3& position, toy::kit::Prefab*) -> std::unique_ptr<toy::kit::IAgent>
    {
        try
        {
            const toy::kit::DefinitionFiles files(Paths(), toy::kit::DefinitionPaths::Characters);
            const auto data = toy::kit::character::ReadCharacterAsset(Paths(), files.Require(id));
            auto desc = toy::kit::character::MakeNPCCreateInfo(data);
            desc.displayName.clear();
            if (onLoad)
            {
                onLoad(data.motions);
            }
            return std::make_unique<toy::kit::CastActor>(app, desc, position);
        }
        catch (const std::exception& error)
        {
            toy::LogError("%s: %s", GetSceneID(), error.what());
            return nullptr;
        }
    });
}

void FieldScene::OnLayoutLoaded()
{
    // 読み込み・検査済みの配置候補のうち、未加入の守護獣だけ生成を抑止する。
    for (const auto& guardian : kGuardians)
    {
        // 再訪の旅は犬丸と二人で出発し、翡翠と猿吉は各地で待つ。
        const bool accompanies = mProgress->CanRevisit() && std::string_view(GetSceneID()) != "Onigashima"
            ? guardian.id == Guardian::Inumaru : mProgress->Recruits().Accompanies(guardian.id, GetSceneID());
        if (Companions().contains(guardian.companion) && !accompanies)
        {
            RegisterCompanion(guardian.companion, [](const toy::kit::PlacementDesc&) {});
        }
    }
}

void FieldScene::SpawnCharacters()
{
    // IScene::InitScene が開始フェーズを決めた後、NPC の配置前に呼ぶ。
    // Field と Snow の Layout.json はどちらも player.type で Characters/Momotaro.json を指定する。
    mPlayer = SpawnLayoutPlayer({}, {.requiresCombat = true});
    if (!mPlayer)
    {
        // GameFlow.json の Field と Snow はこのイベントで Title に戻る。
        EmitSignal("OniTaiji.PlayerSpawnFailed");
        return;
    }
    ConnectSlot(toy::kit::Events::Character::Died,
        [this, hero = mPlayer->GetTargetHandle().InstanceId()](const toy::kit::Event& event)
        {
            if (event.source.instanceId == hero && std::get<std::string>(event.payload.at("role")) == "Player")
            {
                mLost = true;
            }
        });
    BindGuardian();
    if (Phases().Current() == "Revisit")
    {
        return;
    }
    if (mDirectStart && mGuardian && Phases().Current() != "Exploration")
    {
        const auto& npcs = GetSceneLayoutDesc()->npcs;
        const auto master = std::ranges::find(npcs, "Master", &toy::kit::PlacementDesc::targetId);
        if (master != npcs.end())
        {
            auto point = master->position + Vector3(0, 0, mDefeated ? 3.f : 7.f);
            if (SnapToTop(point))
            {
                mPlayer->SetPosition(point);
            }
        }
    }
    ConnectSlot(toy::kit::Events::Scenario::LineShown, [this](const toy::kit::Event& event)
    {
        if (std::get<std::string>(event.payload.at("eventID")) == "PeachResonance" &&
            std::get<std::string>(event.payload.at("lineId")) == "crack")
        {
            sound::kTabletCrack.Play(GetApp());
        }
    });
    ConnectSlot(toy::kit::Events::Item::Collected, [this](const toy::kit::Event& event)
    {
        if (mGuardian && event.source.definitionId == "Object/Peach" && bag && bag->Has("Peach"))
        {
            mProgress->RecordPeach(mGuardian->id);
            mSnapshot = *bag;
            sound::kGet.Play(GetApp());
            mPeachNotice = 3.f;
        }
    });
    if (mGuardian && Phases().Current() == "MasterEvent" && mProgress->Recruits().Has(mGuardian->id))
    {
        SkipRecruitmentGreeting();
    }
    for (const auto& pool : GetSceneLayoutDesc()->dropPools)
    {
        if (pool.id != "FieldPeaches")
        {
            continue;
        }
        for (const auto& type : {"Bunny", "GroveSpirit"})
        {
            OnEnemySpawned(type, [this](toy::kit::Character& enemy)
            {
                if (CarriesDrop(enemy.GetTargetHandle().InstanceId()))
                {
                    auto* light = enemy.GetActorHandle().Resolve()->CreateComponent<toy::PointLightComponent>();
                    light->SetLocalOffset(Vector3{0.f, 1.f, 0.f});
                    light->SetColor(Vector3{1.f, .12f, .38f});
                    light->SetIntensity(3.f);
                    light->SetRadius(4.f);
                }
            });
        }
    }
    if (GetSceneLayoutDesc()->debugDraw)
    {
        mPlayer->EnableSensorDebugLines();
    }
}

void FieldScene::UnloadScene()
{
    // IScene::Unload から呼ばれる。次のシーンに基準線を残さない。
    if (const auto* layout = GetSceneLayoutDesc(); layout && layout->debugDraw)
    {
        toy::DebugDraw::Clear();
    }
}

void FieldScene::Update(float deltaTime)
{
    // 守護獣の会話用カメラが完全に復帰してから、次の会話を開始する。
    if (mResonancePending && Dialogue() && !Dialogue()->IsPlaying())
    {
        StartResonance();
        return;
    }
    if (mPeachNotice > 0.f)
    {
        mPeachNotice -= deltaTime;
    }
    if (CanUsePeaches())
    {
        UpdatePeachPowers(deltaTime);
    }
    UpdateCommandBar();
    CheckObjectives();
    // 同じフレームでボスを倒しても、桃太郎が倒れた場合は敗北を優先する。
    if (mLost || mGroupFailed)
    {
        if (mSnapshot)
        {
            *bag = *mSnapshot;
            mSnapshot.reset();
        }
        if (mLost && !mGroupFailed)
        {
            ShowResult({.title = "敗北", .titleScene = "Title", .retryPhase = mRetryPhase});
        }
        return;
    }
    UpdateGuardian(deltaTime);
    // ポーズ中を除き、IScene::Tick がプレイヤー更新後に呼ぶ。描画の有無は各 Layout.json の debugDraw に従う。
    if (!mPlayer || !GetSceneLayoutDesc()->debugDraw)
    {
        return;
    }

    // 高さ 0 と 5 に、X 軸と Z 軸に平行な基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
