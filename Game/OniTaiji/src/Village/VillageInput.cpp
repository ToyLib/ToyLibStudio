#include "VillageScene.h"
#include "../Field/PeachCommands.h"

namespace onitaiji
{

VillageScene::PhaseControl VillageScene::Controls() const
{
    const auto& phase = Phases().Current();
    if (phase == "VillageReturnMorningWalk")
    {
        return {};
    }
    if (phase.starts_with("VillageReturn") || phase == "VillageDeparture" || mCrest.mCut.Playing() || mSearch.mRecovery.Playing() || (phase == "GrandmotherHealed" && mTablet.mView) ||
        phase == "ShadowOniDefeated" || phase == "VisionFades" || phase == "ActEnd" ||
        phase == "ThirdWaveCleared" || phase == "SecondWaveCleared" || phase == "FirstWaveCleared" ||
        phase == "TabletEcho" || phase == "SealMemory" || phase == "SealMemoryFade")
    {
        return {.blockInput = true, .blockPause = true};
    }
    // 会話待ちの演出はフィールド操作だけを止め、ポーズはレイアウトに従う。
    if (phase == "AfterSealMemory" || phase == "EldersSilent" || phase == "PillarRises" ||
        phase == "IslandSeal" || phase == "TabletMemory" || phase == "Dusk" ||
        phase == "InumaruRun" || phase == "OldFriends" || phase == "PeachSecret" ||
        phase == "Unseal" || phase == "TouchStele" || phase == "FourOaths" ||
        phase == "OathBreak" || phase == "AfterOath" || phase == "PromiseKept" || phase == "ShadowWarning")
    {
        return {.blockInput = true};
    }
    PhaseControl policy{};
    policy.travel = phase == "RevisitLands" || phase == "SilentVillage" ||
        phase == "GrandmotherFound" || phase == "GrandmotherHealed";
    policy.battle = phase == "ShadowBattle" || phase.starts_with("VillageWave");
    if (phase == "GrandmotherFound" || phase == "VillageWave1" ||
        phase == "VillageWave3Purified" || phase == "VillageWaveBoss")
    {
        policy.peaches = {true, false, false};
    }
    else if (phase == "GrandmotherHealed")
    {
        policy.peaches = {false, true, false};
    }
    else if (phase.starts_with("VillageWave2"))
    {
        policy.peaches = {true, true, false};
    }
    else if (phase == "VillageWave3")
    {
        policy.peaches = {true, false, true};
    }
    else if (phase == "PeachPowers" || phase == "SealPurified")
    {
        policy.peaches = {true, true, true};
    }
    return policy;
}

bool VillageScene::AllowsPause() const
{
    return FieldScene::AllowsPause() && !Controls().blockPause;
}

bool VillageScene::CanTravel() const
{
    return Controls().travel;
}

bool VillageScene::IsBattlePhase() const
{
    return Controls().battle;
}

FieldScene::PeachSlots VillageScene::PhasePeaches() const
{
    return Controls().peaches;
}

void VillageScene::ProcessInput(const toy::InputState& input)
{
    const auto blockInput = [this]()
    {
        BlockCommandInput();
        ProcessPlayerInput({}, false);
    };
    const auto& phase = Phases().Current();
    if (phase == "VillageReturnMorningWalk")
    {
        BlockCommandInput();
        ProcessPlayerInput(input, false);
        return;
    }
    if (phase == "VillageReturnFinalChoice" && mReturnCut.Phase() == phase && mReturnCut.Elapsed() >= mDirection.cuts.at("FinalChoice").Duration() &&
        input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2))
    {
        blockInput();
        EmitSignal("OniTaiji.Embrace");
        return;
    }
    if (Controls().blockInput)
    {
        blockInput();
        return;
    }
    if (phase == "GrandmotherHealed" && PeachPressed(input, kMemoryCommand.button))
    {
        blockInput();
        CreateTablet();
        InspectTablet();
        return;
    }
    if (phase == "GrandmotherFound" && PeachPressed(input, kLifeCommand.button))
    {
        blockInput();
        if (NearGrandmother())
        {
            BeginRecovery();
        }
        return;
    }
    if (phase == "VillageCoastRoad" && input.Pressed(toy::Button::A) &&
        !input.Down(toy::Button::L2) && NearCoastRoad())
    {
        blockInput();
        EmitSignal("OniTaiji.LeaveVillage");
        return;
    }
    if (phase == "SilentVillage" && input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2))
    {
        if (const auto clue = NearbyClue())
        {
            blockInput();
            InspectClue(*clue);
            return;
        }
    }
    if (phase == "BlackTablet" && (mTablet.mView || (input.Pressed(toy::Button::A) && NearTablet())))
    {
        blockInput();
        if (!mTablet.mView)
        {
            InspectTablet();
        }
        return;
    }
    FieldScene::ProcessInput(input);
}

} // namespace onitaiji
