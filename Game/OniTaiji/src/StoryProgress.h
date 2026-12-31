#pragma once

#include "Guardians.h"
#include <string>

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
    bool Purify(Guardian region) { return mPurified.insert(region).second && AllPurified(); }
    bool ReturningHome() const { return mReturningHome; }
    void ReturnHome() { mReturningHome = true; }
    void ArriveHome() { mReturningHome = false; }

    bool Inspected(const char* id) const { return mVillageClues.contains(id); }
    void Inspect(const char* id) { mVillageClues.insert(id); }
    bool GrandmotherFound() const { return mGrandmotherFound; }
    void FindGrandmother() { mGrandmotherFound = true; }

    bool GrandmotherHealed() const { return mGrandmotherHealed; }
    void HealGrandmother()
    {
        FindGrandmother();
        mGrandmotherHealed = true;
    }

    bool SawSealMemory() const { return mSawSealMemory; }
    void RecordSealMemory() { mSawSealMemory = true; }

    bool FirstWaveCleared() const { return mFirstWaveCleared; }
    void ClearFirstWave() { mFirstWaveCleared = true; }

    bool SecondWaveCleared() const { return mSecondWaveCleared; }
    bool InvitedToIsland() const { return mInvitedToIsland; }
    void RecordInvitation() { mInvitedToIsland = true; }
    bool ShadowOniDefeated() const { return mShadowOniDefeated; }
    void DefeatShadowOni() { mShadowOniDefeated = true; }
    bool ThirdWaveCleared() const { return mThirdWaveCleared; }
    void ClearSecondWave() { mSecondWaveCleared = true; }
    void ClearThirdWave() { mThirdWaveCleared = true; }

    void Clear()
    {
        mSecondWaveCleared = false;
        mInvitedToIsland = false;
        mShadowOniDefeated = false;
        mThirdWaveCleared = false;
        mFirstWaveCleared = false;
        mSawSealMemory = false;
        mVillageClues.clear();
        mGrandmotherFound = false;
        mGrandmotherHealed = false;
        mRecruits.Clear();
        mPeaches.clear();
        mPurified.clear();
        mReturningHome = false;
        mCanRevisit = false;
        mSawRiverMemory = false;
        mPeachPowersUnlocked = false;
    }

private:
    std::set<std::string> mVillageClues{};
    bool mGrandmotherFound{};
    bool mGrandmotherHealed{};
    bool mSecondWaveCleared{};
    bool mInvitedToIsland{};
    bool mShadowOniDefeated{};
    bool mThirdWaveCleared{};
    bool mFirstWaveCleared{};
    bool mSawSealMemory{};
    bool mReturningHome{};
    bool mCanRevisit{};
    bool mSawRiverMemory{};
    bool mPeachPowersUnlocked{};
    Guardians mRecruits{};
    std::set<Guardian> mPeaches{};
    std::set<Guardian> mPurified{};
};

} // namespace onitaiji
