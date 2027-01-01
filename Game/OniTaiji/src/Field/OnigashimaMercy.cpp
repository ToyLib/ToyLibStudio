#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Animation/AnimationPlayer.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "Physics/PhysWorld.h"
#include <algorithm>

namespace onitaiji
{
namespace
{
// 攻撃判定を出さず、選択中は振り上げた瞬間の姿勢を保つ。
void HoldPose(toy::SkeletalMeshComponent& skin, const char* name, float seconds)
{
    auto* motion = skin.Animation();
    const int clip = motion->Find(name);
    if (clip >= 0)
    {
        if (motion->CurrentClip() != clip)
        {
            motion->Play(clip);
        }
        motion->Pause();
        motion->Seek(seconds);
    }
}
}

void OnigashimaScene::UpdateFarewell(float dt)
{
    const auto& phase = Phases().Current();
    const bool gone = phase == "IslandAltarMercyFarewellEnd";
    auto* master = PlacedPrefab("AltarMaster").Resolve();
    auto* spirit = PlacedPrefab("RasetsumaruSpirit").Resolve();
    if (!master || (!gone && !spirit))
    {
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const bool fading = phase == "IslandAltarMercyFarewellFade";
    const bool entered = mIslandCut.BeginPhase(Phases().Current());
    const auto& cut = mDirection.cuts.at(gone ? "FarewellEnd" : fading ? "FarewellFade" : "Farewell");
    const bool direct = !mIslandView;
    if (entered && direct && Dialogue() && !Dialogue()->IsPlaying())
    {
        // 二人を映すカメラより後ろへ桃太郎と三獣を下げる。
        AssembleOnTrail();
        GetActorHud().OverrideDistance(toy::NameBoardDistance{.maxDistance = 1.f});
        PlacedActor("HandMark").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        auto center = mCalamityLanding + Vector3(0, 0, 2);
        auto left = center - Vector3(2, 0, 0);
        mSpiritOrigin = center + Vector3(2, 0, 0);
        SnapToTop(left);
        SnapToTop(mSpiritOrigin);
        master->SetPosition(left);
        toy::kit::FaceTowardPointXZ(*master, mSpiritOrigin);
        if (spirit)
        {
            UpdateSpirit(0.f);
            spirit->SetPosition(mSpiritOrigin);
            toy::kit::FaceTowardPointXZ(*spirit, left);
        }
    }
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    HoldPose(*hero, "Armature_RPG|sheathe", 1.92f);
    if (entered)
    {
        const auto focus = master->GetPosition() + (gone ? Vector3(.45f, 1.75f, 0) : Vector3(2, 1.85f, 0));
        auto shot = cut.shots.front();
        if (gone && direct)
        {
            shot.blend = .65f;
        }
        toy::kit::cutscene::StageShot(mIslandCut, shot, focus);
        if (fading)
        {
            const float glow = cut.cues.at("Glow");
            const float length = cut.cues.at("Fade") - glow;
            mIslandCut.Wait(glow).Do([this]() { sound::kGlow.Play(GetApp()); });
            for (int i = 0; i < 5; ++i)
            {
                const float t = i * .8f / length;
                const float fade = t * t * (3.f - 2.f * t);
                mIslandCut.Do([this, fade]()
                {
                    PlayParticle("PeachLife", mSpiritOrigin + Vector3(0, 1.6f + 2.f * fade, 0), .8f - .55f * fade);
                });
                if (i < 4)
                {
                    mIslandCut.Wait(.8f);
                }
            }
            mIslandCut.Wait(shot.duration - glow - 3.2f);
        }
        else
        {
            mIslandCut.Wait(shot.duration);
            if (gone)
            {
                mIslandCut.HoldView();
            }
        }
    }
    const bool finished = mIslandCut.Update(dt, *camera, mIslandView);
    if (!gone)
    {
        const float glow = fading ? cut.cues.at("Glow") : 0.f;
        const float t = fading ? std::clamp((mIslandCut.Elapsed() - glow) / (cut.cues.at("Fade") - glow), 0.f, 1.f) : 0.f;
        UpdateSpirit(dt, 1.f - t * t * (3.f - 2.f * t));
    }
    if (finished && (gone || fading))
    {
        EmitSignal(gone ? "OniTaiji.OfferDumpling" : "OniTaiji.SpiritDeparted");
    }
}

void OnigashimaScene::UpdateDumpling(float dt)
{
    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("AltarMaster").Resolve());
    auto* grandpa = PlacedPrefab("Grandfather").Resolve();
    if (!master || !grandpa)
    {
        RequestChange("Title");
        return;
    }
    const bool home = Phases().Current() == "IslandAltarMercyFarewellHome";
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    HoldPose(*hero, "Armature_RPG|sheathe", 1.92f);
    if (Dialogue() && Dialogue()->IsPlaying())
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto& cut = mDirection.cuts.at(home ? "FarewellHome" : "FarewellGift");
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        GetActorHud().OverrideDistance(toy::NameBoardDistance{.maxDistance = 1.f});
        PlacedActor("HandMark").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        const auto center = mCalamityLanding + Vector3(0, 0, 4);
        const auto place = [&](toy::kit::Prefab* body, float x, float z)
        {
            if (!body)
            {
                return;
            }
            auto point = center + Vector3(x, 0, z);
            SnapToTop(point);
            body->SetPosition(point);
            toy::kit::FaceTowardPointXZ(*body, home ? point + Vector3::UnitZ : center);
        };
        place(mPlayer, home ? 0.f : .85f, 0);
        place(master, home ? -2.f : -.85f, 0);
        place(grandpa, 2.2f, -1);
        place(PlacedPrefab("InumaruCompanion").Resolve(), 1.3f, 1.5f);
        place(PlacedPrefab("SarukichiCompanion").Resolve(), -2.8f, 1.5f);
        place(PlacedPrefab("HisuiCompanion").Resolve(), 3.4f, -1);
        const auto focus = center + Vector3(0, 1.5f, 0);
        toy::kit::cutscene::StageShot(mIslandCut, cut.shots.front(), focus);
        if (home)
        {
            mProgress->ReturnFromIsland();
            mIslandCut.Wait(cut.Duration());
        }
        else
        {
            auto* item = CreateActor<toy::Actor>();
            mDumpling = item->GetHandle();
            auto* sweet = item->CreateComponent<toy::PrimitiveComponent>();
            sweet->SetSphere(.13f);
            sweet->SetColor(Vector3(1.f, .83f, .42f));
            sweet->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
            master->PlayAnimationOnce(mInspectArm, mMasterIdle);
            const float receive = cut.cues.at("Receive");
            mIslandCut.Wait(receive).Do([this, sweet]()
            {
                if (!bag || !bag->Remove("Kibidango"))
                {
                    RequestChange("Title");
                    return;
                }
                sound::kGet.Play(GetApp());
                sweet->SetVisible(false);
            }).Wait(cut.Duration() - receive);
        }
    }
    mIslandCut.Update(dt, *camera, mIslandView);
    if (home || mIslandCut.Elapsed() >= cut.cues.at("Receive"))
    {
        return;
    }
    auto* item = mDumpling.Resolve();
    const float pass = cut.cues.at("Pass");
    const float t = std::clamp((mIslandCut.Elapsed() - pass) / (cut.cues.at("Receive") - pass), 0.f, 1.f);
    Matrix4 joint;
    const auto from = hero->BoneWorld("hand_L", joint) ? Vector3::Transform(Vector3::Zero, joint) :
        mPlayer->GetPosition() + Vector3(0, 1.35f, 0);
    // 師匠の左手は独立した手首ボーンがないため、前腕から掌までの距離を使う。
    auto* skin = master->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    const auto to = skin && skin->BoneWorld("Forearm.L", joint) ?
        Vector3::Transform(Vector3(.12f, -.385f, .09f), joint) :
        master->GetPosition() + Vector3(.45f, 1.55f, .22f);
    item->SetPosition(Vector3::Lerp(from, to, t * t * (3.f - 2.f * t)) + Vector3(0, t * (1.f - t), 0));
}

void OnigashimaScene::UpdateMercy(float dt)
{
    if (Phases().Current() == "IslandAltarMercyFarewellGift" || Phases().Current() == "IslandAltarMercyFarewellHome")
    {
        UpdateDumpling(dt);
        return;
    }
    if (Phases().Current().starts_with("IslandAltarMercyFarewell"))
    {
        UpdateFarewell(dt);
        return;
    }
    UpdateSpirit(dt);
    if (mIslandCut.Phase() != "IslandAltarMercyRelease" || mIslandCut.Elapsed() < mDirection.cuts.at("MercyRelease").cues.at("Clear"))
    {
        UpdateHandMark(dt);
    }
    auto* shadow = dynamic_cast<toy::kit::Character*>(PlacedPrefab("Magakage").Resolve());
    auto* actor = shadow ? shadow->GetActorHandle().Resolve() : nullptr;
    auto* dark = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    if (!dark || !hero)
    {
        return;
    }

    auto* camera = GetApp()->GetCameraManager();
    const auto& phase = Phases().Current();
    const bool raising = phase == "IslandAltarMercyRaise";
    // 会話中はシナリオ側にカメラを預け、二人の姿勢だけ保つ。
    constexpr float kSheathed = 1.92f;
    if (Dialogue() && Dialogue()->IsPlaying())
    {
        mPlayer->SetDialogueMotionEnabled(true);
        shadow->SetDialogueMotionEnabled(true);
        HoldPose(*dark, "Armature_RPG|dead", .4f);
        HoldPose(*hero, "Armature_RPG|sheathe", kSheathed);
        return;
    }
    const bool entered = mIslandCut.BeginPhase(Phases().Current());
    const bool release = phase == "IslandAltarMercyRelease";
    const bool sheathe = phase == "IslandAltarMercySheathe";
    if (entered && !mIslandView)
    {
        mPlayer->CancelAttack();
        mPlayer->ReleaseTarget();
        if (auto* defeated = mBossEncounter.Resolve())
        {
            defeated->SetVisible(false);
        }
        GetActorHud().OverrideDistance(toy::NameBoardDistance{.maxDistance = 1.f});
        AssembleOnTrail();
        DressShadow(*dark);
        for (auto* body : {mPlayer, shadow})
        {
            auto point = mCalamityLanding + Vector3(0, 0, body == shadow ? 4.5f : 7.5f);
            // 影の配置位置は決戦の出現地点と重なる。足元はキャラクターを除いた地形に合わせる。
            toy::GroundHit ground;
            if (!GetApp()->GetPhysWorld()->Terrain().HighestAt(point, ground))
            {
                toy::LogError("Onigashima: mercy position outside terrain");
                RequestChange("Title");
                return;
            }
            point.y = ground.y;
            body->SetCollisionEnabled(false);
            if (auto* gravity = body->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
            body->SetPosition(point);
        }
        toy::kit::FaceTowardPointXZ(*mPlayer, shadow->GetPosition());
        toy::kit::FaceTowardPointXZ(*shadow, mPlayer->GetPosition());
        mShadowOrigin = shadow->GetPosition();
        PlaceSpectators();
    }
    const auto& raise = mDirection.cuts.at("MercyRaise");
    if (entered)
    {
        const auto focus = mCalamityLanding + Vector3(0, 1.85f, 6);
        if (release)
        {
            const auto& cut = mDirection.cuts.at("MercyRelease");
            const auto& first = cut.shots.at(0);
            const auto& hand = cut.shots.at(1);
            const auto& last = cut.shots.at(2);
            const float clear = cut.cues.at("Clear");
            const auto home = mPlayer->GetPosition();
            mPlayer->SetDialogueMotionEnabled(false);
            shadow->SetDialogueMotionEnabled(false);
            sound::kResonance.Play(GetApp());
            dark->SetContourColor(Vector3(1.f, .72f, .35f));
            toy::kit::cutscene::StageShot(mIslandCut, first, focus);
            mIslandCut.Wait(first.duration).Do([this, shadow, home, hand]()
            {
                shadow->SetVisible(false);
                PlayParticle("PeachLife", home + Vector3(0, 1.55f, 0), .6f);
                // 刀を納めた後の手の位置はカット開始時に取得する。
                const auto palm = PlacedActor("HandMark").Resolve()->GetPosition();
                GetApp()->GetCameraManager()->RetargetTemporaryView(mIslandView, palm + toy::kit::cutscene::ShotOffset(hand.eye),
                    palm + toy::kit::cutscene::ShotOffset(hand.target), hand.blend);
            }).Wait(clear - first.duration).Do([this]()
            {
                auto* mark = PlacedActor("HandMark").Resolve();
                mark->GetComponent<toy::MeshComponent>()->SetVisible(false);
                sound::kGlow.Play(GetApp());
                PlayParticle("PeachLife", mark->GetPosition(), .28f);
            }).Wait(first.duration + hand.duration - clear);
            toy::kit::cutscene::StageShot(mIslandCut, last, home + Vector3(0, 1.65f, 0));
            mIslandCut.Wait(last.duration).HoldView();
        }
        else
        {
            auto shot = mDirection.cuts.at(sheathe ? "MercySheathe" : "MercyRaise").shots.front();
            if (!raising)
            {
                shot.blend = 0.f;
            }
            if (!mIslandView)
            {
                toy::kit::cutscene::StageShot(mIslandCut, shot, focus);
            }
            // 選択中は刀を止め、ProcessInput の A 入力だけで次へ進む。
            if (raising || sheathe)
            {
                mIslandCut.Wait(shot.duration);
            }
        }
    }
    const bool finished = mIslandCut.Update(dt, *camera, mIslandView);
    const float time = mIslandCut.Elapsed();
    const float raised = raising ? time : raise.Duration();
    HoldPose(*dark, "Armature_RPG|dead", std::min(.4f, raised * .5f));
    if (release)
    {
        HoldPose(*hero, "Armature_RPG|sheathe", kSheathed);
        const auto& cut = mDirection.cuts.at("MercyRelease");
        const float merge = cut.cues.at("Merge");
        const float t = std::clamp((time - merge) / (cut.shots.front().duration - merge), 0.f, 1.f);
        const float ease = t * t * (3.f - 2.f * t);
        shadow->SetPosition(Vector3::Lerp(mShadowOrigin, mPlayer->GetPosition(), ease));
        dark->SetOpacity(1.f - ease);
        if (finished)
        {
            EmitSignal("OniTaiji.MarkCleared");
        }
        return;
    }
    if (sheathe)
    {
        HoldPose(*hero, "Armature_RPG|sheathe", std::min(kSheathed, time));
        return;
    }
    const float t = std::clamp((raised - .45f) / 1.2f, 0.f, 1.f);
    HoldPose(*hero, "Armature_RPG|pumpSS", .17f * t * t * (3.f - 2.f * t));
    if (raising && finished)
    {
        EmitSignal("OniTaiji.BladeRaised");
    }
}
}
