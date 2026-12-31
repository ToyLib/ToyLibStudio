#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
bool OnigashimaScene::NearCore() const
{
    return mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), mCalamityLanding, 5.f);
}

std::string OnigashimaScene::CoreObjective() const
{
    const auto& phase = Phases().Current();
    if (phase == "IslandAltarCoreExpose")
    {
        return "翡翠「まだ終わってない！　胸の赤い核が残ってるわ！」";
    }
    if (phase == "IslandAltarCoreCleansing")
    {
        return "桃太郎「この手で……穢れだけを、焼き払うんだ！」";
    }
    if (phase == "IslandAltarCorePurified")
    {
        return "三つの桃の力で、災いの核を浄化した。";
    }
    if (!NearCore())
    {
        return "広場に浮かぶ赤い核に近づこう";
    }
    if (phase == "IslandAltarCoreLife")
    {
        return "犬丸「かすかに鼓動が聞こえるよ！」　L2＋←　草原の桃で生命を注ごう";
    }
    if (phase == "IslandAltarCoreMemory")
    {
        return "翡翠「この鼓動をたどって！」　L2＋↑　雪原の桃で記憶を呼び戻そう";
    }
    return "猿吉「今だ、桃太郎！」　L2＋→　山岳の桃で穢れを焼き払おう";
}

void OnigashimaScene::UpdateCore(float dt)
{
    const auto& phase = Phases().Current();
    if (phase == "IslandAltarCorePurified")
    {
        return;
    }
    auto* core = PlacedActor("CalamityCore").Resolve();
    auto* mesh = core->GetComponent<toy::MeshComponent>();
    const auto center = mCalamityLanding + Vector3(0, 2.f, 0);
    auto* camera = GetApp()->GetCameraManager();
    const bool expose = phase == "IslandAltarCoreExpose";
    const bool cleanse = phase == "IslandAltarCoreCleansing";
    if (expose && mExposeTime == 0.f)
    {
        mCooldowns = {};
        PlayParticle("ShadowBurst", mCoreStart, 1.5f);
        sound::kBlackMark.Play(GetApp());
        mIslandView = camera->BeginTemporaryView(mCoreStart + Vector3(4, 2, 8), mCoreStart, .45f);
    }
    mExposeTime += dt;
    auto point = center;
    if (expose)
    {
        const float t = std::clamp((mExposeTime - .65f) / 2.3f, 0.f, 1.f);
        point = Vector3::Lerp(mCoreStart, center, t * t * (3.f - 2.f * t));
        point.y += 7.f * t * (1.f - t);
        if (mExposeTime >= .5f)
        {
            camera->RetargetTemporaryView(mIslandView, point + Vector3(4, 2, 8), point, 0.f);
        }
    }
    const float previous = mCleanseTime;
    if (cleanse)
    {
        if (previous == 0.f)
        {
            sound::kResonance.Play(GetApp());
            mIslandView = camera->BeginTemporaryView(center + Vector3(5, 2, 8), center, .45f);
        }
        mCleanseTime += dt;
    }
    constexpr float kRelease = 2.2f;
    const float merge = std::min(1.f, mCleanseTime / kRelease);
    core->SetPosition(point);
    core->SetScale((1.f + .08f * std::sin(mExposeTime * 6.f)) * (1.f - merge * merge));
    mesh->SetVisible(merge < 1.f);
    mesh->SetContourColor(Vector3(1.f, .1f + .9f * merge, .08f + .92f * merge));
    mesh->SetContourFactor(1.08f);
    UpdateCorePeaches(center, merge);
    if (previous < kRelease && mCleanseTime >= kRelease)
    {
        sound::kSealBreak.Play(GetApp());
        PlayParticle("PeachPurify", center, 2.5f);
        PlayParticle("PeachLife", center, 1.6f);
    }
    if (mIslandView)
    {
        camera->UpdateTemporaryView(mIslandView, dt);
    }
    if ((expose && mExposeTime >= 3.8f) || mCleanseTime >= 4.f)
    {
        camera->CancelTemporaryView(mIslandView);
        mIslandView = 0;
        toy::kit::FaceTowardPointXZ(*mPlayer, center);
        EmitSignal(expose ? "OniTaiji.CoreExposed" : "OniTaiji.CorePurified");
    }
}
} // namespace onitaiji
