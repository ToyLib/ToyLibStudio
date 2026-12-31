#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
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
        if (mShadowRise.Elapsed() < mDirection.cuts.at("ShadowRise").cues.at("Caption1"))
        {
            return "犬丸「桃太郎、足元を見て！」";
        }
        if (mShadowRise.Elapsed() < mDirection.cuts.at("ShadowRise").cues.at("Caption2"))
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
    const bool appearing = Phases().Current() == "IslandAltarCoreSpirit";
    if (!mSpiritReady)
    {
        mSpiritReady = true;
        spirit->SetCollisionEnabled(false);
        skin->SetContourColor(Vector3(1.f, .83f, .45f));
        skin->SetGlowColor(Vector3(.55f, .36f, .12f));
        toy::kit::FaceTowardPointXZ(*spirit, mPlayer->GetPosition());
        mSpiritPulse = appearing ? 0.f : 12.f;
    }
    float fade = 1.f;
    if (appearing)
    {
        const auto& cut = mDirection.cuts.at("CoreSpirit");
        const auto& shot = cut.shots.front();
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            RallyGuardians();
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", origin + Vector3(0, 2, 0), 2.f);
            toy::kit::cutscene::StageShot(mIslandCut, shot, origin);
            mIslandCut.Wait(shot.duration);
        }
        mIslandCut.Update(dt, *camera, mIslandView);
        const float rise = cut.cues.at("Rise");
        const float t = std::clamp((mIslandCut.Elapsed() - rise) / (cut.cues.at("Peak") - rise), 0.f, 1.f);
        fade = t * t * (3.f - 2.f * t);
        if (mIslandView)
        {
            const auto focus = origin + toy::kit::cutscene::ShotOffset(shot.target) + Vector3(0, 4, 0) * fade;
            camera->RetargetTemporaryView(mIslandView, origin + toy::kit::cutscene::ShotOffset(shot.eye) + Vector3(0, 3, 5) * fade, focus, 0.f);
        }
    }
    mSpiritPulse += 3.f * dt;
    skin->SetOpacity(opacity * fade * (.68f + .04f * std::sin(mSpiritPulse)));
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
    auto point = center;
    float merge{};
    bool finished{};
    if (expose)
    {
        const auto& cut = mDirection.cuts.at("CoreExpose");
        const auto& shot = cut.shots.front();
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            mCooldowns = {};
            PlayParticle("ShadowBurst", mCoreStart, 1.5f);
            sound::kBlackMark.Play(GetApp());
            toy::kit::cutscene::StageShot(mIslandCut, shot, mCoreStart);
            mIslandCut.Wait(shot.duration).ReturnView(.75f).Wait(.05f);
        }
        finished = mIslandCut.Update(dt, *camera, mIslandView);
        const float drop = cut.cues.at("Drop");
        const float t = std::clamp((mIslandCut.Elapsed() - drop) / (cut.cues.at("Rest") - drop), 0.f, 1.f);
        point = Vector3::Lerp(mCoreStart, center, t * t * (3.f - 2.f * t));
        point.y += 7.f * t * (1.f - t);
        if (mIslandCut.Elapsed() >= drop && mIslandCut.Elapsed() < shot.duration)
        {
            camera->RetargetTemporaryView(mIslandView, point + toy::kit::cutscene::ShotOffset(shot.eye), point + toy::kit::cutscene::ShotOffset(shot.target), 0.f);
        }
    }
    if (cleanse)
    {
        const auto& cut = mDirection.cuts.at("CoreCleansing");
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            sound::kResonance.Play(GetApp());
            toy::kit::cutscene::AppendShots(mIslandCut, cut, center, {{"Release", [this, center]()
            {
                sound::kSealBreak.Play(GetApp());
                PlayParticle("PeachPurify", center, 2.5f);
                PlayParticle("PeachLife", center, 1.6f);
            }}});
        }
        finished = mIslandCut.Update(dt, *camera, mIslandView);
        merge = std::min(1.f, mIslandCut.Elapsed() / cut.cues.at("Release"));
    }
    mCorePulse += dt * 6.f;
    core->SetPosition(point);
    core->SetScale((1.f + .08f * std::sin(mCorePulse)) * (1.f - merge * merge));
    mesh->SetVisible(merge < 1.f);
    mesh->SetContourColor(Vector3(1.f, .1f + .9f * merge, .08f + .92f * merge));
    mesh->SetContourFactor(1.08f);
    UpdateCorePeaches(center, merge);
    if (finished)
    {
        // 浄化の構図はそのまま羅刹丸の出現へ引き継ぐ。
        toy::kit::FaceTowardPointXZ(*mPlayer, center);
        EmitSignal(expose ? "OniTaiji.CoreExposed" : "OniTaiji.CorePurified");
    }
}
} // namespace onitaiji
