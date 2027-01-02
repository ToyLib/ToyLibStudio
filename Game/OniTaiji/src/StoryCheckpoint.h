#pragma once

#include "StoryProgress.h"
#include "KitGameplay/Item/Inventory.h"
#include <optional>

namespace onitaiji
{
// F9 は指定された時点の進行を構築する。再挑戦では獲得済みの物語進行を保持する。
class StoryCheckpoint
{
public:
    static bool IsIslandFinalAct(std::string_view phase)
    {
        return phase == "Landing" || phase == "Landed" || phase.starts_with("Island");
    }

    bool Prepare(std::string_view scene, std::string_view phase, StoryProgress& progress,
                 toy::kit::Inventory* bag)
    {
        progress.Clear();
        const bool village = scene == "Village";
        const bool home = village && phase.starts_with("VillageReturn");
        const bool morning = scene == "River" && phase.starts_with("RiverMorning");
        const bool island = scene == "Onigashima" && IsIslandFinalAct(phase);
        const bool dawn = village && phase == "VillageDawn";
        const bool departure = village && (phase == "VillageCoastRoad" || phase == "VillageDeparture");
        const bool finalAct = home || morning || island || dawn || departure || scene == "Coast";

        if (finalAct)
        {
            progress.RestoreActThree();
            if (home || morning || phase == "IslandAltarMercyFarewellHome")
            {
                progress.ReturnFromIsland();
            }
            if (home && (phase == "VillageReturnPeach" || phase == "VillageReturnNewborn" ||
                         phase.starts_with("VillageReturnFinal")))
            {
                progress.BringPeachHome();
            }
        }
        else if (phase == "Revisit" || phase == "PeachResonance")
        {
            progress.RecordRiverMemory();
            progress.UnlockPeachPowers();
            progress.UnlockRevisits();
        }

        int peaches{};
        for (const auto& guardian : kGuardians)
        {
            // 各地の桃の取得は、師匠との会話による加入よりも早い。
            const bool current = scene == guardian.region && !progress.CanRevisit();
            if (current && phase == "Exploration")
            {
                break;
            }
            if (phase == "PeachResonance")
            {
                progress.Purify(guardian.id);
            }
            progress.RecordPeach(guardian.id);
            ++peaches;
            if (current)
            {
                break;
            }
            progress.Recruits().Recruit(guardian.id);
        }

        if (!bag)
        {
            return !finalAct;
        }
        bag->Clear();
        if (peaches && !bag->Add("Peach", peaches))
        {
            return false;
        }
        if (finalAct && !dawn)
        {
            const int count = progress.ReturnedFromIsland() ? StoryProgress::kReturnDumplings :
                StoryProgress::kDepartureDumplings;
            if (!bag->Add("Kibidango", count))
            {
                return false;
            }
        }
        Capture(*bag);
        return true;
    }

    void Capture(const toy::kit::Inventory& bag)
    {
        mInventory = bag;
    }

    void RestoreInventory(toy::kit::Inventory& bag)
    {
        if (mInventory)
        {
            bag = *mInventory;
            mInventory.reset();
        }
    }

private:
    std::optional<toy::kit::Inventory> mInventory;
};
}
