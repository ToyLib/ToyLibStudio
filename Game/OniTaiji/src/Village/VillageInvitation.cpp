#include "KitCutscene/ShotSequence.h"
#include "../Audio/EventSound.h"
#include "VillageScene.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

void VillageScene::UpdateInvitation(float dt)
{
    const auto& phase = Phases().Current();
    if (!mInvitation.mInvitationReady)
    {
        JoinDefenders();
        RestoreDefenders();
        mInvitation.mInvitationReady = true;
        for (const auto& member : PartyMembers())
        {
            if (auto* actor = member.Resolve())
            {
                ConstrainToPlayArea(*actor);
                if (!mProgress->ShadowOniDefeated())
                {
                    PlayParticle("PeachPurify", actor->GetPosition());
                }
            }
        }
        mProgress->DefeatShadowOni();
        mRetryPhase.clear();
    }
    if (phase == "ActEnd")
    {
        return;
    }

    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("MasterVision").Resolve());
    auto* actor = master ? master->GetActorHandle().Resolve() : nullptr;
    auto* skin = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    if (!skin)
    {
        toy::LogError("Village: missing MasterVision mesh");
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const bool fade = phase == "VisionFades";
    auto& timeline = fade ? mInvitation.mFade : mInvitation.mCut;
    const auto& cut = mDirection.cuts.at(fade ? "VisionFade" : "Vision");
    const auto& shot = cut.shots.at(0);
    const auto origin = master->GetPosition();
    const auto focus = origin + Vector3(0, 2.f, 0);
    if (!timeline.Started())
    {
        master->SetCollisionEnabled(false);
        skin->SetContourColor(Vector3(.12f, .45f, .66f));
        skin->SetGlowColor(Vector3(.08f, .35f, .6f));
        if (!mInvitation.mCut.Started())
        {
            // 最後の一撃をどこで放っても、参道の中央を空けて幻影を囲む。
            int slot{};
            for (const auto& member : PartyMembers())
            {
                if (auto* body = member.Resolve())
                {
                    const float x = slot < 2 ? 0.f : (slot == 2 ? -3.f : 3.f);
                    body->SetPosition(origin + Vector3(x, 0, slot == 0 ? -6.f : -8.f));
                    toy::kit::FaceTowardPointXZ(*body, origin);
                    ++slot;
                }
            }
            toy::kit::FaceTowardPointXZ(*master, mPlayer->GetPosition());
        }
        if (!fade)
        {
            skin->SetOpacity(0.f);
            timeline.Wait(cut.LeadIn());
        }
        timeline.Do([this, fade, origin, focus]()
        {
            sound::kMasterVision.Play(GetApp());
            if (!fade)
            {
                PlayParticle("PeachMemory", mPlayer->GetPosition() + Vector3(0, 1.6f, 0));
            }
            PlayParticle("PeachMemory", fade ? focus : origin);
        });
        toy::kit::cutscene::StageShot(timeline, shot, origin);
        timeline.Wait(shot.duration);
    }
    const bool finished = timeline.Update(dt, *camera, mInvitation.mView);
    const float elapsed = timeline.Elapsed();
    const float duration = cut.cues.at(fade ? "Vanish" : "Appear") - cut.LeadIn();
    const float t = std::clamp((elapsed - cut.LeadIn()) / duration, 0.f, 1.f);
    const float alpha = t * t * (3.f - 2.f * t);
    skin->SetOpacity((fade ? 1.f - alpha : alpha) * (.56f + .035f * std::sin(elapsed * 8.f)));
    if (!fade && finished)
    {
        PlayArrivalDialogue("MasterInvitation");
    }
    if (fade && finished)
    {
        // 暗転中も幻影の消えた場所を映し、シーン終了時に視点を解放する。
        EmitSignal("OniTaiji.VisionGone");
    }
}

} // namespace onitaiji
