#pragma once

#include "Guardians.h"
#include "KitGameplay/Quest/Quest.h"
#include "KitGameplay/Progress/Progress.h"
#include <set>
#include <string>
#include <array>
#include <algorithm>
#include <string_view>

namespace onitaiji
{

// 守護獣の加入前にも、その地域の桃は取得できる。
class StoryProgress
{
public:
    Guardians& Recruits() { return mRecruits; }
    const Guardians& Recruits() const { return mRecruits; }
    bool HasPeach(Guardian region) const { return mPeaches.contains(region); }
    bool RecordPeach(Guardian region) { return mPeaches.insert(region).second; }
    bool HasAllPeaches() const { return mPeaches.size() == kGuardians.size(); }

    void RecordRiverMemory() { mSawRiverMemory = true; }
    bool SawRiverMemory() const { return mSawRiverMemory; }

    bool PeachPowersUnlocked() const { return mPeachPowersUnlocked; }
    void UnlockPeachPowers() { mPeachPowersUnlocked = true; }

    bool CanRevisit() const { return mCanRevisit; }
    void UnlockRevisits() { mCanRevisit = true; }

    bool IsPurified(Guardian region) const { return mPurified.contains(region); }
    bool AllPurified() const { return mPurified.size() == kGuardians.size(); }
    int PurifiedCount() const { return static_cast<int>(mPurified.size()); }
    bool Purify(Guardian region) { return mPurified.insert(region).second; }
    bool ReturningHome() const { return mReturningHome; }
    void ReturnHome() { mReturningHome = true; }
    void ArriveHome() { mReturningHome = false; }

    toy::kit::QuestProgress& VillageSearch() { return mVillageClues; }
    bool Inspected(const char* id) const { return mVillageClues.Done(id); }
    void Inspect(const char* id) { mVillageClues.Complete(id); }

    // 村の防衛戦は一本道。通過した最新の節目だけを記録する。
    bool GrandmotherFound() const { return mVillage >= Checkpoint::Found; }
    bool GrandmotherHealed() const { return mVillage >= Checkpoint::Healed; }
    bool SawSealMemory() const { return mVillage >= Checkpoint::Memory; }
    bool FirstWaveCleared() const { return mVillage >= Checkpoint::First; }
    bool SecondWaveCleared() const { return mVillage >= Checkpoint::Second; }
    bool ThirdWaveCleared() const { return mVillage >= Checkpoint::Third; }
    bool ShadowOniDefeated() const { return mVillage >= Checkpoint::Boss; }

    void FindGrandmother() { Advance(Checkpoint::Found); }
    void HealGrandmother() { Advance(Checkpoint::Healed); }
    void RecordSealMemory() { Advance(Checkpoint::Memory); }
    void ClearFirstWave() { Advance(Checkpoint::First); }
    void ClearSecondWave() { Advance(Checkpoint::Second); }
    void ClearThirdWave() { Advance(Checkpoint::Third); }
    void DefeatShadowOni() { Advance(Checkpoint::Boss); }

    void ReturnFromIsland() { Advance(Checkpoint::Returned); }
    bool ReturnedFromIsland() const { return mVillage >= Checkpoint::Returned; }
    void BringPeachHome() { Advance(Checkpoint::PeachHome); }
    static constexpr int kDepartureDumplings{6};
    static constexpr int kReturnDumplings{kDepartureDumplings - 1};

    // 第三幕の開始地点と、村を経由しないデバッグ開始で同じ進行を復元する。
    void RestoreActThree()
    {
        RecordRiverMemory();
        UnlockPeachPowers();
        UnlockRevisits();
        DefeatShadowOni();
        for (const auto& guardian : kGuardians)
        {
            Purify(guardian.id);
            Recruits().Recruit(guardian.id);
        }
    }

    void RestoreVillagePhase(std::string_view phase)
    {
        for (const auto& entry : kCheckpoints)
        {
            if (entry.phase == phase)
            {
                Advance(entry.step);
                break;
            }
        }
    }

    const char* VillageEntry() const
    {
        for (const auto& entry : kCheckpoints)
        {
            if (entry.step == mVillage)
            {
                return entry.phase;
            }
        }
        return AllPurified() ? "SilentVillage" : "RevisitLands";
    }

    toy::kit::Progress Snapshot(const std::string& scene) const
    {
        toy::kit::Progress result;
        result.scene = scene;
        for (const auto& entry : kCheckpoints)
        {
            if (entry.step == mVillage)
            {
                result.milestone = entry.phase;
            }
        }
        result.Set("River", mSawRiverMemory);
        result.Set("Powers", mPeachPowersUnlocked);
        result.Set("Revisit", mCanRevisit);
        result.Set("Returning", mReturningHome);
        for (const auto& guardian : kGuardians)
        {
            const std::string region = guardian.region;
            result.Set("Peach." + region, HasPeach(guardian.id));
            result.Set("Purified." + region, IsPurified(guardian.id));
            result.Set("Joined." + region, mRecruits.Has(guardian.id));
        }
        for (const auto& clue : mVillageClues.Completed())
        {
            result.Set("Clue." + clue);
        }
        return result;
    }

    bool Restore(const toy::kit::Progress& saved)
    {
        StoryProgress next;
        next.RestoreVillagePhase(saved.milestone);
        next.mSawRiverMemory = saved.Has("River");
        next.mPeachPowersUnlocked = saved.Has("Powers");
        next.mCanRevisit = saved.Has("Revisit");
        next.mReturningHome = saved.Has("Returning");
        for (const auto& guardian : kGuardians)
        {
            const std::string region = guardian.region;
            if (saved.Has("Peach." + region))
            {
                next.RecordPeach(guardian.id);
            }
            if (saved.Has("Purified." + region))
            {
                next.Purify(guardian.id);
            }
            if (saved.Has("Joined." + region))
            {
                next.Recruits().Recruit(guardian.id);
            }
        }
        for (const auto& flag : saved.flags)
        {
            if (flag.starts_with("Clue.") && flag.size() > 5)
            {
                next.mVillageClues.Complete(flag.substr(5));
            }
        }
        if (next.Snapshot(saved.scene) != saved)
        {
            return false;
        }
        *this = std::move(next);
        return true;
    }

    void Clear()
    {
        mVillage = Checkpoint::None;
        mVillageClues.Clear();
        mRecruits.Clear();
        mPeaches.clear();
        mPurified.clear();
        mReturningHome = false;
        mCanRevisit = false;
        mSawRiverMemory = false;
        mPeachPowersUnlocked = false;
    }

private:
    toy::kit::QuestProgress mVillageClues;
    enum class Checkpoint
    {
        None, Found, Healed, Memory, First, Second, Third, Boss, Returned, PeachHome
    };
    struct Entry
    {
        Checkpoint step;
        const char* phase;
    };
    static constexpr std::array kCheckpoints{
        Entry{Checkpoint::Found, "GrandmotherFound"},
        Entry{Checkpoint::Healed, "GrandmotherHealed"},
        Entry{Checkpoint::Memory, "AfterSealMemory"},
        Entry{Checkpoint::First, "FirstWaveCleared"},
        Entry{Checkpoint::Second, "SecondWaveCleared"},
        Entry{Checkpoint::Third, "ThirdWaveCleared"},
        Entry{Checkpoint::Boss, "ShadowOniDefeated"},
        Entry{Checkpoint::Returned, "VillageReturn"},
        Entry{Checkpoint::PeachHome, "VillageReturnPeach"}
    };
    void Advance(Checkpoint step)
    {
        mVillage = std::max(mVillage, step);
    }
    Checkpoint mVillage{Checkpoint::None};
    bool mReturningHome{};
    bool mCanRevisit{};
    bool mSawRiverMemory{};
    bool mPeachPowersUnlocked{};
    Guardians mRecruits{};
    std::set<Guardian> mPeaches{};
    std::set<Guardian> mPurified{};
};

} // namespace onitaiji
