#include "VillageScene.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Mesh/MeshComponent.h"
#include <algorithm>

namespace onitaiji
{
namespace
{
// 現在の一本道の物語順。ファイル中の記載順には依存しない。
constexpr std::string_view kStory[]{
    "Home", "FindShrine", "OldPromise", "HomeAgain", "Dusk", "InumaruRun", "BeyondShrine",
    "AskElders", "OldFriends", "PeachSecret", "NightShrine", "Unseal", "Stele", "TouchStele",
    "FourOaths", "OathBreak", "AfterOath", "PromiseKept", "ShadowWarning", "ShadowBattle",
    "PeachLesson", "PeachPowers", "SealPurified", "BlackTablet", "TabletMemory", "EldersSilent",
    "PillarRises", "IslandSeal", "SealRevealed", "RevisitLands", "SilentVillage", "GrandmotherFound", "GrandmotherHealed",
    "TabletEcho", "SealMemory", "SealMemoryFade", "AfterSealMemory", "VillageWave1", "FirstWaveCleared",
    "VillageWave2WestMist", "VillageWave2West", "VillageWave2EastMist", "VillageWave2East", "SecondWaveCleared",
    "VillageWave3", "VillageWave3Purified", "ThirdWaveCleared", "VillageWaveBoss", "ShadowOniDefeated",
    "VisionFades", "InvitedToIsland"
};

bool Reached(std::string_view phase, std::string_view checkpoint)
{
    const auto current = std::ranges::find(kStory, phase);
    return current != std::end(kStory) && current >= std::ranges::find(kStory, checkpoint);
}
}

void VillageScene::PreparePhaseStart(const std::string& phase)
{
    FieldScene::PreparePhaseStart(phase);
    if (Reached(phase, "SilentVillage"))
    {
        mProgress->UnlockRevisits();
        for (const auto& guardian : kGuardians)
        {
            mProgress->Purify(guardian.id);
        }
        if (phase == "InvitedToIsland")
        {
            mProgress->RecordInvitation();
        }
        if (Reached(phase, "ShadowOniDefeated"))
        {
            mProgress->DefeatShadowOni();
        }
        if (Reached(phase, "ThirdWaveCleared"))
        {
            mProgress->ClearThirdWave();
        }
        if (Reached(phase, "SecondWaveCleared"))
        {
            mProgress->ClearSecondWave();
        }
        if (Reached(phase, "FirstWaveCleared"))
        {
            mProgress->ClearFirstWave();
        }
        if (Reached(phase, "AfterSealMemory"))
        {
            mProgress->RecordSealMemory();
        }
        if (Reached(phase, "GrandmotherHealed"))
        {
            mProgress->HealGrandmother();
        }
        else if (phase == "GrandmotherFound")
        {
            mProgress->FindGrandmother();
        }
    }
    if (Reached(phase, "AskElders"))
    {
        mProgress->RecordRiverMemory();
    }
    if (Reached(phase, "PeachPowers"))
    {
        mProgress->UnlockPeachPowers();
    }
}

void VillageScene::RestoreVillage()
{
    const auto& phase = Phases().Current();
    if (Reached(phase, "SilentVillage"))
    {
        RestoreSilentVillage();
        if (phase == "SealMemoryFade")
        {
            ShowOath(true);
            HoldOath();
        }
        return;
    }
    if (Reached(phase, "Dusk"))
    {
        SetLanterns(0);
    }
    if (!mPlayer || !Reached(phase, "AskElders"))
    {
        return;
    }
    const auto* approach = FindMarker("ShrineApproach");
    const auto* spot = FindMarker("PromiseRight");
    if (!approach || !spot)
    {
        toy::LogError("Village: missing shrine placement");
        RequestChange("Title");
        return;
    }
    mPlayer->SetPosition(approach->position);
    if (phase == "AskElders")
    {
        toy::kit::FaceTowardPointXZ(*mPlayer, Vector3(0, 0, 3));
    }
    mGuardPosition = spot->position;
    if (auto* dog = PlacedPrefab(kDog).Resolve())
    {
        dog->SetPosition(Reached(phase, "AfterOath") ? mGuardPosition : approach->position + Vector3(3, 0, 0));
        toy::kit::FaceTowardPointXZ(*dog, mPlayer->GetPosition());
    }
    const bool opened = Reached(phase, "Stele");
    if (Reached(phase, "PeachSecret") && !Reached(phase, "ShadowWarning") && !LightShrine(opened))
    {
        return;
    }
    if (opened)
    {
        PlacedActor("OathStele").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    if (phase == "OathBreak")
    {
        ShowOath(true);
        HoldOath();
    }
    if (Reached(phase, "ShadowWarning") && !Reached(phase, "SealPurified"))
    {
        SetLanterns(3);
        if (!StartMist())
        {
            return;
        }
    }
    if (Reached(phase, "IslandSeal"))
    {
        ShowPillar(1.f);
    }
    else if (Reached(phase, "ShadowBattle"))
    {
        if (Reached(phase, "PeachLesson"))
        {
            ++mBeastCount;
        }
        JoinBattle();
    }
}
} // namespace onitaiji
