#include "KitScenario/Cutscene/ShotSequence.h"
#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>

namespace onitaiji
{
void OnigashimaScene::DefineWorld()
{
    RegisterCast("Grandfather");
    RegisterCast("Momotaro", {}, "Magakage");
    RegisterCast("Rasetsumaru", {}, "RasetsumaruSpirit");
    RegisterCast("CalamityAwakened", [this](const toy::kit::CharacterDesc& motion)
    {
        mUnfurlClip = motion.motions.custom.at("unfurl");
    }, "UnfoldingCalamity");
    RegisterCast("Master", [this](const toy::kit::CharacterDesc& motion)
    {
        mMasterRun = motion.ResolveMotions().chase;
        mMasterIdle = motion.ResolveMotions().idle;
        mInspectArm = motion.motions.custom.at("inspectArm");
    }, "AltarMaster");
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        const bool farewell = scenario == "SpiritFarewell";
        const bool spirit = farewell || scenario == "SpiritReunion" || scenario == "MarkSurge";
        const char* partner = spirit ? "RasetsumaruSpirit" :
            (scenario == "FinalChallenge" || scenario == "AcceptShadow") ? "Magakage" : "AltarMaster";
        if (mIslandView && (scenario == "ShareDumpling" || spirit || scenario == "MasterSacrifice" ||
                            scenario == "AcceptShadow" || scenario == "FinalChallenge"))
        {
            HoldCutsceneView(mIslandView);
        }
        if (!mPlayer)
        {
            RequestChange("Title");
            return;
        }
        const auto first = farewell ? PlacedPrefab("AltarMaster") : mPlayer->GetTargetHandle();
        toy::kit::DialogueShotDesc shot;
        if (farewell)
        {
            shot.sideDistance = 7.f;
            shot.towardFirst = 0.f;
            shot.eyeHeight = 2.6f;
            shot.targetHeight = 1.85f;
        }
        if (!Dialogue() || !Dialogue()->Play(scenario, {farewell ? "AltarMaster" : "Momotaro", first},
            {partner, PlacedPrefab(partner)}, {}, shot))
        {
            toy::LogError("Onigashima: cannot play %s", scenario.c_str());
            RequestChange("Title");
        }
        else if (scenario == "ShareDumpling")
        {
            PlayerRuntime()->SetDialogue(true);
            mPlayer->SetDialogueMotionEnabled(true);
            UpdateDumpling(0.f);
        }
        else if (scenario == "AcceptShadow")
        {
            // 会話ステートへの遷移で待機姿勢になるため、停止前に納刀姿勢を再適用する。
            PlayerRuntime()->SetDialogue(true);
            UpdateMercy(0.f);
        }
    });
}

std::string OnigashimaScene::AltarObjective() const
{
    const float time = mIslandCut.Phase() == Phases().Current() ? mIslandCut.Elapsed() : 0.f;
    if (Phases().Current() == "IslandAltarCaptive")
    {
        return mDirection.cuts.at("Captive").CaptionAt(time);
    }
    if (Phases().Current() == "IslandAltarReveal")
    {
        return mDirection.cuts.at("Reveal").CaptionAt(time);
    }
    if (Phases().Current() == "IslandAltarTruth")
    {
        return NearBonds() ? "A　お爺さんの縄をほどく" : "祭壇の正面へ行き、お爺さんの縄をほどこう";
    }
    if (Phases().Current() == "IslandAltarRupture")
    {
        return mDirection.cuts.at("Rupture").CaptionAt(time);
    }
    if (Phases().Current() == "IslandAltarCalamity")
    {
        return mDirection.cuts.at("Descent").CaptionAt(time);
    }
    return {};
}

void OnigashimaScene::UpdateAltar(float dt)
{
    const auto& phase = Phases().Current();
    const auto altar = PlacedActor("OniAltar").Resolve()->GetPosition();
    auto* captive = dynamic_cast<toy::kit::Character*>(PlacedPrefab("Grandfather").Resolve());
    if (!captive || !mPlayer)
    {
        return;
    }
    // 祭壇の天板に足を合わせ、二重の縛めの中心に固定する。
    if (!mCaptivePlaced)
    {
        mCaptivePlaced = true;
        captive->SetCollisionEnabled(false);
        if (auto* gravity = captive->Gravity())
        {
            gravity->SetTickEnabled(false);
        }
        captive->SetPosition(altar + Vector3(0, 1.2f, 0));
        toy::kit::FaceDirectionXZ(*captive, Vector3::UnitZ);
    }
    if (phase == "IslandAltarRupture")
    {
        UpdateRupture(dt, *captive);
        return;
    }
    if (phase == "IslandGateOpen")
    {
        if (toy::kit::NearXZ(mPlayer->GetPosition(), altar, 14.f))
        {
            EmitSignal("OniTaiji.AltarFound");
        }
        return;
    }
    if (phase == "IslandAltarSilence")
    {
        // 戦闘用の師匠が一礼して退場するまで、会話用の師匠を重ねない。
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            mIslandCut.Wait(1.5f).WaitUntil([this]() { return mBossEncounter.HasLeft(); });
        }
        if (mIslandCut.Update(dt, *GetApp()->GetCameraManager(), mIslandView))
        {
            AssembleOnTrail();
            EmitSignal("OniTaiji.MasterYields");
        }
        return;
    }
    if (phase != "IslandAltarCaptive" && phase != "IslandAltarReveal")
    {
        return;
    }
    const bool reveal = phase == "IslandAltarReveal";
    auto* camera = GetApp()->GetCameraManager();
    auto* master = PlacedPrefab("AltarMaster").Resolve();
    if (reveal && !master)
    {
        return;
    }
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        const auto& shot = mDirection.cuts.at(reveal ? "Reveal" : "Captive").shots.at(0);
        const auto origin = reveal ? master->GetPosition() : altar;
        if (reveal)
        {
            toy::kit::FaceTowardPointXZ(*master, mPlayer->GetPosition());
            sound::kDarkMist.Play(GetApp());
            PlayParticle("ShadowBurst", master->GetPosition());
        }
        toy::kit::FaceTowardPointXZ(*mPlayer, origin + toy::kit::cutscene::ShotOffset(shot.target));
        toy::kit::cutscene::StageShot(mIslandCut, shot, origin);
        mIslandCut.Wait(shot.duration);
    }
    if (!mIslandCut.Update(dt, *camera, mIslandView))
    {
        return;
    }
    if (!reveal)
    {
        EmitSignal("OniTaiji.MasterAppears");
    }
    else
    {
        RallyGuardians();
        toy::kit::cutscene::CancelView(*camera, mIslandView);
        EmitSignal("OniTaiji.MasterRevealed");
    }
}

void OnigashimaScene::ReviveGuardians()
{
    for (const auto& item : GetSceneLayoutDesc()->companions)
    {
        auto* member = PlacedPrefab(item.targetId).Resolve();
        if (!member || member->IsDefeated())
        {
            auto placement = item;
            if (Phases().Current() == "IslandAltarFinalClones")
            {
                // 操作中の仲間は動かさず、倒れた仲間だけを広場の手前に戻す。
                placement.position = mCalamityLanding + Vector3(std::clamp(item.position.x, -2.f, 2.f), 0, 10);
                PlayParticle("PeachLife", placement.position);
            }
            Companions().at(item.type)(placement);
        }
    }
}

void OnigashimaScene::RallyGuardians()
{
    ReviveGuardians();
    AssembleOnTrail();
}
} // namespace onitaiji
