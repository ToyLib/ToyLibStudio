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
    if (!mInvitationReady)
    {
        JoinDefenders();
        mInvitationReady = true;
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
    if (phase == "InvitedToIsland")
    {
        if (!mProgress->InvitedToIsland())
        {
            mProgress->RecordInvitation();
        }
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
    float& elapsed = fade ? mFadeTime : mVisionTime;
    const auto origin = master->GetPosition();
    const auto focus = origin + Vector3(0, 2.f, 0);
    if (elapsed == 0.f)
    {
        master->SetCollisionEnabled(false);
        skin->SetContourColor(Vector3(.12f, .45f, .66f));
        skin->SetGlowColor(Vector3(.08f, .35f, .6f));
        if (mVisionTime == 0.f)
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
        if (fade)
        {
            PlayParticle("PeachMemory", focus);
        }
        else
        {
            skin->SetOpacity(0.f);
        }
    }
    const float previous = elapsed;
    elapsed += dt;
    const float start = fade ? 0.f : 1.35f;
    if (!fade && previous < start && elapsed >= start)
    {
        PlayParticle("PeachMemory", mPlayer->GetPosition() + Vector3(0, 1.6f, 0));
        PlayParticle("PeachMemory", origin);
    }
    if (elapsed >= start && !mNightView)
    {
        mNightView = camera->BeginTemporaryView(origin + Vector3(2.f, 2.5f, -5.f), focus, .55f);
    }
    if (mNightView)
    {
        camera->UpdateTemporaryView(mNightView, dt);
    }
    const float t = std::clamp((elapsed - start) / 1.6f, 0.f, 1.f);
    const float alpha = t * t * (3.f - 2.f * t);
    skin->SetOpacity((fade ? 1.f - alpha : alpha) * (.56f + .035f * std::sin(elapsed * 8.f)));
    if (fade && elapsed >= 2.f)
    {
        if (mNightView)
        {
            camera->CancelTemporaryView(mNightView);
            mNightView = 0;
        }
        EmitSignal("OniTaiji.VisionGone");
    }
}

} // namespace onitaiji
