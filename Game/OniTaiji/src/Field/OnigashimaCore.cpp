#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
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
    if (phase == "IslandAltarCoreShadowRise")
    {
        if (mShadowTime < 2.7f)
        {
            return "犬丸「桃太郎、足元を見て！」";
        }
        if (mShadowTime < 5.5f)
        {
            return "猿吉「おい……影だけが動いてるぞ！」";
        }
        return "桃太郎「……ぼくと、同じ顔……？」";
    }
    if (phase == "IslandAltarCoreShadowReady")
    {
        return "禍影・桃太郎が現れた。";
    }
    if (phase == "IslandAltarCoreSpirit" || phase == "IslandAltarCoreMark" || phase == "IslandAltarCoreOffer")
    {
        return {};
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

void OnigashimaScene::UpdateSpirit(float dt, float opacity)
{
    auto* spirit = PlacedPrefab("RasetsumaruSpirit").Resolve();
    auto* actor = spirit ? spirit->GetActorHandle().Resolve() : nullptr;
    auto* skin = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    if (!skin)
    {
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto origin = spirit->GetPosition();
    if (mSpiritTime == 0.f)
    {
        spirit->SetCollisionEnabled(false);
        skin->SetContourColor(Vector3(1.f, .83f, .45f));
        skin->SetGlowColor(Vector3(.55f, .36f, .12f));
        if (Phases().Current() == "IslandAltarCoreSpirit")
        {
            RallyGuardians();
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", origin + Vector3(0, 2, 0), 2.f);
            if (!mIslandView)
            {
                mIslandView = camera->BeginTemporaryView(origin + Vector3(5, 4, 8),
                                                         origin + Vector3(0, 2, 0), 0.f);
            }
        }
        else
        {
            // 会話後から直接開始したときも魂を残す。
            mSpiritTime = 4.f;
        }
        toy::kit::FaceTowardPointXZ(*spirit, mPlayer->GetPosition());
    }
    mSpiritTime += dt;
    const float t = std::clamp((mSpiritTime - .4f) / 2.4f, 0.f, 1.f);
    const float fade = t * t * (3.f - 2.f * t);
    skin->SetOpacity(opacity * fade * (.68f + .04f * std::sin(mSpiritTime * 3.f)));
    if (mIslandView && Phases().Current() == "IslandAltarCoreSpirit")
    {
        const auto focus = origin + Vector3(0, 2.f + 4.f * fade, 0);
        camera->RetargetTemporaryView(mIslandView, origin + Vector3(5, 4 + 3 * fade, 8 + 5 * fade), focus, 0.f);
        camera->UpdateTemporaryView(mIslandView, dt);
    }
}

void OnigashimaScene::UpdateCore(float dt)
{
    const auto& phase = Phases().Current();
    if (phase == "IslandAltarCoreSpirit" || phase == "IslandAltarCoreMark" ||
        phase == "IslandAltarCoreOffer" || phase.starts_with("IslandAltarCoreShadow"))
    {
        UpdateSpirit(dt);
        if (phase != "IslandAltarCoreSpirit")
        {
            UpdateHandMark(dt);
        }
        if (phase.starts_with("IslandAltarCoreShadow"))
        {
            UpdateShadowRise(dt);
        }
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
    const float previousExpose = mExposeTime;
    mExposeTime += dt;
    auto point = center;
    if (expose)
    {
        const float t = std::clamp((mExposeTime - .65f) / 2.3f, 0.f, 1.f);
        point = Vector3::Lerp(mCoreStart, center, t * t * (3.f - 2.f * t));
        point.y += 7.f * t * (1.f - t);
        // 核が静止してから操作用のカメラへ引き、復帰中は追尾を止める。
        if (previousExpose < 3.f && mExposeTime >= 3.f)
        {
            camera->ReturnTemporaryView(mIslandView, .75f);
        }
        else if (mExposeTime >= .5f && mExposeTime < 3.f)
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
    if (mIslandView && camera->UpdateTemporaryView(mIslandView, dt) == toy::CameraManager::ViewState::Restored)
    {
        mIslandView = 0;
    }
    if ((expose && mExposeTime >= 3.8f && !mIslandView) || mCleanseTime >= 4.f)
    {
        // 浄化の構図はそのまま羅刹丸の出現へ引き継ぐ。
        toy::kit::FaceTowardPointXZ(*mPlayer, center);
        EmitSignal(expose ? "OniTaiji.CoreExposed" : "OniTaiji.CorePurified");
    }
}
} // namespace onitaiji
