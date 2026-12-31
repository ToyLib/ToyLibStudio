#include "VillageScene.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Mesh/MeshComponent.h"
#include <algorithm>

namespace onitaiji
{

void VillageScene::RestoreVillage()
{
    // フェーズ確定後に F9 と同じ順序を参照する。未読の定義を先取りしない。
    const auto& phase = Phases().Current();
    if (phase == "VillageReturnPeach" || phase == "VillageReturnNewborn" ||
        phase.starts_with("VillageReturnFinal"))
    {
        if (mDirectStart)
        {
            mProgress->RestoreActThree();
            mProgress->BringPeachHome();
            if (!bag || !bag->Add("Kibidango", StoryProgress::kReturnDumplings))
            {
                RequestChange("Title");
                return;
            }
        }
        UpdatePeachHome(0.f);
        return;
    }
    if (phase.starts_with("VillageReturnPorch") || phase.starts_with("VillageReturnMorning"))
    {
        mProgress->RestoreActThree();
        mProgress->ReturnFromIsland();
        if (!bag || !bag->Add("Kibidango", StoryProgress::kReturnDumplings))
        {
            RequestChange("Title");
            return;
        }
        UpdateWelcome(0.f);
        return;
    }
    if (phase == "VillageDawn" || phase == "VillageCoastRoad" || phase == "VillageDeparture" || phase.starts_with("VillageReturn"))
    {
        RestoreDawn();
        return;
    }
    const auto order = Phases().Desc().ProgressionOrder();
    const auto current = std::ranges::find(order, phase);
    if (current == order.end())
    {
        return;
    }
    const auto reached = [&](std::string_view checkpoint)
    {
        return std::ranges::find(order, checkpoint) <= current;
    };
    if (mDirectStart)
    {
        if (reached("AskElders"))
        {
            mProgress->RecordRiverMemory();
        }
        if (reached("PeachPowers"))
        {
            mProgress->UnlockPeachPowers();
        }
        if (reached("RevisitLands"))
        {
            mProgress->UnlockRevisits();
        }
        if (reached("SilentVillage"))
        {
            for (const auto& guardian : kGuardians)
            {
                mProgress->Purify(guardian.id);
            }
            for (auto it = order.begin(); it <= current; ++it)
            {
                mProgress->RestoreVillagePhase(*it);
            }
        }
    }
    if (reached("SilentVillage"))
    {
        RestoreSilentVillage();
        if (phase == "SealMemoryFade")
        {
            ShowOath(true);
            HoldOath();
        }
        return;
    }
    if (reached("Dusk"))
    {
        SetLanterns(0);
    }
    if (!mPlayer || !reached("AskElders"))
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
    mDefense.mGuardPosition = spot->position;
    if (auto* dog = PlacedPrefab(kDog).Resolve())
    {
        dog->SetPosition(reached("AfterOath") ? mDefense.mGuardPosition : approach->position + Vector3(3, 0, 0));
        toy::kit::FaceTowardPointXZ(*dog, mPlayer->GetPosition());
    }
    const bool opened = reached("Stele");
    if (reached("PeachSecret") && !reached("ShadowWarning") && !LightShrine(opened))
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
    if (reached("ShadowWarning") && !reached("SealPurified"))
    {
        SetLanterns(3);
        if (!StartMist())
        {
            return;
        }
    }
    if (reached("IslandSeal"))
    {
        ShowPillar(1.f);
    }
    else if (reached("ShadowBattle"))
    {
        if (reached("PeachLesson"))
        {
            ++mDefense.mBeastCount;
        }
        JoinBattle();
    }
}
} // namespace onitaiji
