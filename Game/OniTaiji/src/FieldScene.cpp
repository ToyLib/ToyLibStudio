#include "ToyLib.h"
#include "Graphics/Light/PointLightComponent.h"
#include "FieldScene.h"
#include "KitPhase/PhaseJson.h"
#include "KitCore/DefinitionPaths.h"

namespace onitaiji {

void FieldScene::DefineWorld()
{
    if (std::string_view(GetSceneID()) == "Field" && mGuardians->HasPeach(Guardian::Inumaru))
    {
        // 取得後は所持者を再配置せず、犬丸戦または師匠との会話から再開する。
        using namespace toy::kit;
        const DefinitionPaths paths(*GetApp()->GetAssetManager());
        auto phases = ReadPhases(paths.Source(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Phases)));
        phases.initial = mGuardians->Has(Guardian::Inumaru) ? "MasterEvent" : "MidBoss";
        SetPhases(std::move(phases));
    }
}

void FieldScene::OnLayoutLoaded()
{
    // 読み込み・検査済みの配置候補のうち、未加入の守護獣だけ生成を抑止する。
    for (const auto& guardian : kGuardians)
    {
        if (Companions().contains(guardian.companion) && !mGuardians->Accompanies(guardian.id, GetSceneID()))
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
    ConnectSlot(toy::kit::Events::Phase::Entered, [this](const toy::kit::Event&)
    {
        CollectStagePeach();
    });
    if (mGuardian && Phases().Current() == "MasterEvent" && mGuardians->Has(mGuardian->id))
    {
        SkipRecruitmentGreeting();
    }
    for (const auto& pool : GetSceneLayoutDesc()->dropPools)
    {
        if (pool.id != "FieldPeaches")
        {
            continue;
        }
        for (const auto& type : {"Bunny", "Cactoro"})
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
    if (mPeachNotice > 0.f)
    {
        mPeachNotice -= deltaTime;
    }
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
