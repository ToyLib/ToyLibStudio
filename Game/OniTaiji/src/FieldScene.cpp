#include "ToyLib.h"
#include "FieldScene.h"

namespace onitaiji {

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
