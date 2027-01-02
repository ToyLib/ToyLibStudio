#include "KitScenario/Phase/PhaseJson.h"
#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "Environment/TimeOfDaySystem.h"
#include "KitScenario/Phase/PhaseController.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "TestSupport.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include <limits>

using namespace toy::kit;

static const Event death{.name="Character.Died", .payload={{"role","Enemy"}}};

static void CheckField(const std::string& scene, const std::string& scenario)
{
    const auto root = "Game/OniTaiji/KitGear/Scenes/" + scene + "/";
    auto document = ReadPhases(root + "Phases.json");
    auto layout = LoadSceneLayout(root + "Layout.json");
    CHECK(layout);
    std::vector<std::string> enemies, npcs;
    for (const auto& item : layout->desc.spawners)
    {
        enemies.push_back(item.id);
        if (item.id == "InumaruBoss")
        {
            CHECK(item.type == "Inumaru");
            CHECK(item.points.size() == 1 && item.points.front().maxAlive == 1);
        }
    }
    for (const auto& item : layout->desc.npcs) npcs.push_back(item.targetId);
    document.ValidateReferences(enemies, npcs, [&](const auto& id) { return id == scenario || id == "PeachResonance"; });
    CHECK(ParsePhases(PhasesJson(document)) == document);
    const auto master = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Master.json");
    CHECK(master.interaction && !master.interaction->enabled);
    const auto& spec = *master.interaction;
    const auto& phase = document.phases.at("MasterEvent");
    CHECK(phase.InteractionEnabled("Master", spec) && spec.requireGrounded);
    CHECK(spec.radius == 3.5f && spec.prompt == "師匠に話しかける" && spec.signal == "Interaction.Activated");
    CHECK(!document.phases.at("Exploration").InteractionEnabled("Master", spec));
    const auto& slot = phase.events.at(0);
    CHECK(slot.signal == spec.signal && slot.target == "Master" && slot.playerRole == "Momotaro" && slot.scenario == scenario);
    CHECK(slot.SlotFilter().Matches({.name=spec.signal, .payload={{"placementId","Master"}}}));
    CHECK(!slot.SlotFilter().Matches({.name=spec.signal, .payload={{"placementId","Other"}}}));
    std::map<std::string, InteractionSpec> interactions{{"Master", *master.interaction}};
    if (scene == "Field")
    {
        const auto object = ReadObject("Game/OniTaiji/KitGear/Objects/Peach.json");
        CHECK(object.interaction && object.interaction->enabled && object.interaction->itemId == "Peach");
        interactions.emplace("Object/Peach", *object.interaction);
        CHECK(std::ranges::none_of(layout->desc.staticObjects, [](const auto& item) { return item.type == "Object/Peach"; }));
        CHECK(layout->desc.dropPools.size() == 1 && layout->desc.dropPools.front().count == 1);
        ValidateDropPhases(document, layout->desc.dropPools, interactions);
    }
    document.ValidateInteractions(interactions, {{"Object/Peach", "Object/Peach"}}, [&](const auto& id) { return id == scenario || id == "PeachResonance"; });
    for (const auto& [id, phase] : document.phases)
        CHECK(phase.events.size() == ((id == "MasterEvent" || id == "PeachResonance") ? 1u : 0u));

    PhaseController phases;
    phases.Start(document, "MasterEvent");
    CHECK(phases.Current() == "MasterEvent" && phases.Desc().initial == "Exploration");
    phases.Start(document, "Removed");
    CHECK(phases.Current() == "Exploration");
    phases.Start(std::move(document));
    CHECK(!phases.HandleEvent({.name="Character.Died", .payload={{"role","NPC"}}}));
    for (int i = 0; i < 9; ++i) phases.HandleEvent(death);
    CHECK(phases.Current() == "Exploration" && !phases.State()->Present("Master"));
    for (const auto& id : enemies)
    {
        const auto expected = (id == "InumaruBoss" || id == "HisuiBoss") ? SpawnerState::Inactive
            : SpawnerState::Once;
        CHECK(phases.State()->Spawner(id) == expected);
    }
    for (const auto& id : npcs)
    {
        CHECK(phases.State()->Present(id) == (id != "Master" && id != "SnowGuardian"));
    }
    if (scene == "Snow")
    {
        CHECK(phases.Desc().phases.at("Revisit").Present("SnowGuardian"));
        CHECK(!phases.Desc().phases.at("MidBoss").Present("SnowGuardian"));
    }
    phases.HandleEvent(death);
    if (scene == "Field")
    {
        CHECK(phases.Current() == "Exploration");
        CHECK(!phases.HandleEvent({.name="Item.Collected", .payload={{"itemId","Peach"}}}));
        const Event peach{.name="Item.Collected", .payload={{"itemId","Peach"}, {"dropId","FieldPeaches"}}};
        CHECK(!phases.HandleEvent({.name="Item.Collected", .payload={{"itemId","Apple"}}}));
        CHECK(phases.Objectives().at("Peaches").current == 0);
        CHECK(phases.Objectives().at("Peaches").required == 1);
        CHECK(phases.HandleEvent(peach));
        CHECK(!phases.HandleEvent(peach));
        CHECK(phases.Current() == "MidBoss" && !phases.State()->Present("Master"));
        CHECK(phases.State()->Spawner("InumaruBoss") == SpawnerState::Once);
        for (const auto& id : enemies)
            if (id != "InumaruBoss") CHECK(phases.State()->Spawner(id) == SpawnerState::Inactive);
    }
    else
    {
        auto kill = death;
        phases.RegisterSpawn("OrcCamp", 99, 4);
        phases.ReportDespawn(99);
        kill.source.instanceId = 99;
        CHECK(!phases.HandleEvent(kill));
        CHECK(phases.Objectives().at("OrcCamp").lost == 1);
        CHECK(phases.Objectives().at("OrcCamp").current == 0);
        auto restart = phases.Desc();
        phases.Start(std::move(restart));
        for (int i = 1; i <= 8; ++i)
        {
            phases.RegisterSpawn(i <= 4 ? "OrcCamp" : "DinoCamp", i, 4);
            kill.source.instanceId = i;
            CHECK(!phases.HandleEvent(kill));
            CHECK(!phases.HandleEvent(kill));
        }
        CHECK(phases.Current() == "Exploration");
        CHECK(phases.HandleEvent({.name = "OniTaiji.PeachSecured"}));
        CHECK(phases.Current() == "MidBoss" && !phases.State()->Present("Master"));
        CHECK(phases.State()->Spawner("HisuiBoss") == SpawnerState::Once);
        CHECK(phases.State()->Spawner("DinoCamp") == SpawnerState::ExitStage);
        CHECK(phases.State()->Spawner("OrcCamp") == SpawnerState::ExitStage);
        CHECK(!phases.HandleEvent({.name="Character.Exited", .payload={{"role","Enemy"}}}));
    }
    CHECK(!phases.HandleEvent(death));
    CHECK(phases.HandleEvent({.name = "OniTaiji.GuardianDefeated"}));
    CHECK(phases.Current() == "MasterEvent");
    phases.HandleEvent(death);
    for (const auto& id : enemies)
    {
        const bool cleared = (scene == "Field" && id != "InumaruBoss") || id == "HisuiBoss";
        CHECK(phases.State()->Spawner(id) == (cleared ? SpawnerState::Inactive : SpawnerState::ExitStage));
    }
    for (const auto& id : npcs)
    {
        CHECK(phases.State()->Present(id) == (id != "SnowGuardian"));
    }
    CHECK(!phases.HandleEvent({.name="OniTaiji.GoSnow"}));
}

static void CheckDropPlan()
{
    auto file = LoadSceneLayout("Game/OniTaiji/KitGear/Scenes/Field/Layout.json");
    CHECK(file);
    auto& layout = file->desc;
    layout.spawners.resize(2);
    for (auto& group : layout.spawners)
    {
        group.sampleCount = 5;
    }
    layout.dropPools = {{"Fruit", "Object/Peach", {"BunnyCamp", "CactoroCamp"}, 3}};
    std::string error;
    auto saved = ParseSceneLayoutDocument("Game/OniTaiji/KitGear/Scenes/Field/Layout.json", SceneLayoutJson(layout), error);
    CHECK(saved && saved->desc == layout);
    for (double ratio : {0.0, 0.5, 1.0})
    {
        auto adjusted = layout.spawners;
        for (auto& group : adjusted)
        {
            SpawnDifficultyDesc{ratio}.Apply(group);
        }
        CHECK(PlanSpawns(adjusted, layout.dropPools, 42) == PlanSpawns(layout.spawners, layout.dropPools, 42));
    }
    std::set<std::pair<size_t, size_t>> seen;
    for (unsigned seed = 0; seed < 100; ++seed)
    {
        const auto plan = PlanSpawns(layout.spawners, layout.dropPools, seed);
        CHECK(plan.size() == 10 && plan == PlanSpawns(layout.spawners, layout.dropPools, seed));
        CHECK(std::ranges::count(plan, 0u, &SpawnChoice::group) == 5);
        CHECK(std::ranges::count(plan, "Fruit", &SpawnChoice::pool) == 3);
        std::set<std::pair<size_t, size_t>> unique;
        for (auto& slot : plan)
        {
            CHECK(unique.emplace(slot.group, slot.point).second);
            seen.emplace(slot.group, slot.point);
        }
    }
    CHECK(seen.size() == 13);
    auto phases = ReadPhases("Game/OniTaiji/KitGear/Scenes/Field/Phases.json");
    auto& exploration = phases.phases.at("Exploration");
    exploration.spawners["BunnyCamp"] = exploration.spawners["CactoroCamp"] = SpawnerState::Once;
    exploration.transitions.front().when.filter["dropId"] = "Fruit";
    const auto peach = ReadObject("Game/OniTaiji/KitGear/Objects/Peach.json");
    ValidateDropPhases(phases, layout.dropPools, {{"Object/Peach", *peach.interaction}});
    exploration.spawners["BunnyCamp"] = SpawnerState::Active;
    bool invalidPhase{};
    try
    {
        ValidateDropPhases(phases, layout.dropPools, {{"Object/Peach", *peach.interaction}});
    }
    catch (const std::invalid_argument&)
    {
        invalidPhase = true;
    }
    CHECK(invalidPhase);
    layout.dropPools.front().count = 11;
    bool rejected{};
    try
    {
        ValidateDropPools(layout.spawners, layout.dropPools);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
}

int main()
{
    PhaseDesc graph;
    graph.initial = "Start";
    graph.phases["Start"].transitions = {{.next = "Right"}, {.next = "Left"}};
    graph.phases["Left"].transitions = {{.next = "End"}};
    graph.phases["Right"].transitions = {{.next = "End"}};
    graph.phases["End"].transitions = {{.next = "Start"}};
    graph.phases["Return"].transitions = {{.next = "Again"}};
    graph.phases["Again"] = {};
    graph.phases["Cycle"].transitions = {{.next = "Cycle"}};
    CHECK((graph.ProgressionOrder() == std::vector<std::string>{
        "Start", "Right", "Left", "End", "Return", "Again", "Cycle"}));
    const auto villagePhases = ReadPhases("Game/OniTaiji/KitGear/Scenes/Village/Phases.json");
    // 木札の回想から戻る際、襲撃の会話が始まる前に暗転を解除する。
    CHECK(ParsePhases(PhasesJson(villagePhases)) == villagePhases);
    auto arrival = villagePhases;
    auto& arrivalPhase = arrival.phases.at("FirstWaveCleared");
    CHECK(arrivalPhase.ScenarioAfterCut("Hisui") == "HisuiArrives");
    CHECK(arrivalPhase.ScenarioAfterCut("Vision").empty());
    arrivalPhase.transitions.front().when.filter.at("eventID") = std::string("Alternate");
    CHECK(ParsePhases(PhasesJson(arrival)).phases.at("FirstWaveCleared").ScenarioAfterCut("Hisui") == "Alternate");
    for (const auto* scenario : {"Alternate", "HisuiArrives"})
    {
        auto conflict = arrival;
        conflict.phases.at("FirstWaveCleared").events.push_back({.scenario = scenario, .startDelay = 0.f});
        try
        {
            conflict.Validate();
            CHECK(false);
        }
        catch (const std::invalid_argument& error)
        {
            CHECK(std::string(error.what()).find("PhaseStart conflicts with afterCut") != std::string::npos);
        }
    }
    arrivalPhase.transitions.front().when.count = 2;
    try
    {
        arrival.Validate();
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    const auto& afterMemory = villagePhases.phases.at("AfterSealMemory");
    CHECK(afterMemory.screen && afterMemory.screen->fadeIn > 0.f);
    CHECK(!afterMemory.events.empty() && afterMemory.events.front().startDelay);
    CHECK(afterMemory.screen->fadeIn <= *afterMemory.events.front().startDelay);
    auto broken = villagePhases;
    broken.phases.at("AfterSealMemory").screen.reset();
    bool rejectedBlackout{};
    try
    {
        broken.Validate();
    }
    catch (const std::invalid_argument& error)
    {
        rejectedBlackout = std::string(error.what()).find("SealMemoryFade -> AfterSealMemory") != std::string::npos;
    }
    CHECK(rejectedBlackout);
    const auto village = villagePhases.ProgressionOrder();
    CHECK((village == std::vector<std::string>{
        "Home", "FindShrine", "OldPromise", "HomeAgain", "Dusk", "InumaruRun", "BeyondShrine",
        "AskElders", "OldFriends", "PeachSecret", "NightShrine", "Unseal", "Stele", "TouchStele",
        "FourOaths", "OathBreak", "AfterOath", "PromiseKept", "ShadowWarning", "ShadowBattle",
        "PeachLesson", "PeachPowers", "SealPurified", "BlackTablet", "TabletMemory", "EldersSilent",
        "PillarRises", "IslandSeal", "SealRevealed", "RevisitLands", "SilentVillage", "GrandmotherFound", "GrandmotherHealed",
    "TabletEcho", "SealMemory", "SealMemoryFade", "AfterSealMemory", "VillageWave1", "FirstWaveCleared",
    "VillageWave2WestMist", "VillageWave2West", "VillageWave2EastMist", "VillageWave2East", "SecondWaveCleared",
    "VillageWave3", "VillageWave3Purified", "ThirdWaveCleared", "VillageWaveBoss", "ShadowOniDefeated",
    "VisionFades", "ActEnd", "VillageDawn", "VillageCoastRoad", "VillageDeparture", "VillageReturn", "VillageReturnFriends", "VillageReturnRest", "VillageReturnSupper",
    "VillageReturnSupperFade", "VillageReturnPorch", "VillageReturnPorchEnd",
    "VillageReturnMorning", "VillageReturnMorningSendoff", "VillageReturnMorningAlone", "VillageReturnMorningWalk", "VillageReturnPeach", "VillageReturnNewborn", "VillageReturnFinalHorns", "VillageReturnFinalChoice", "VillageReturnFinalEmbrace", "VillageReturnFinalMemory", "VillageReturnFinalTeacher", "VillageReturnFinalName", "VillageReturnFinalCredits", "VillageReturnFinalSpring", "VillageReturnFinalTale", "VillageReturnFinalAct", "VillageReturnFinalEnd"}));

    CheckDropPlan();
    {
        auto ending = ReadPhases("Game/OniTaiji/KitGear/Scenes/Ending/Phases.json");
        CHECK(ParsePhases(PhasesJson(ending)) == ending);
        auto& card = ending.phases.at("ActEnd").screen;
        CHECK(card && card->title == "第一幕　鬼退治　完" && card->hold == 2.5f);
        card->fadeIn = -1.f;
        bool rejected{};
        try
        {
            ending.Validate();
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    {
        // 同じイベントで達成した目標と、同名の進行キーを区別する。
        auto goals = ParsePhases(R"({"initial":"A","phases":{
            "A":{"type":"Gameplay","transitions":[
                {"event":"Test.Visit","next":"Special","all":[
                    {"objective":"One","complete":true},
                    {"objective":"Two","complete":false},
                    {"key":"One","op":"Equal","value":0}]},
                {"event":"Test.Visit","objective":"One","next":"Done"},
                {"event":"Test.Visit","count":2,"objective":"Two","next":"Done"}]},
            "Special":{"type":"Gameplay","transitions":[{"event":"Test.Back","next":"A"}]},
            "Done":{"type":"Gameplay"}}})");
        CHECK(ParsePhases(PhasesJson(goals)) == goals);
        PhaseController run;
        run.SetProgressValue("One", 0);
        run.Start(goals);
        const Event visit{.name = "Test.Visit"};
        CHECK(!run.HandleEvent(visit, false));
        CHECK(run.HandleEvent(visit) && run.Current() == "Special");
        CHECK(run.HandleEvent({.name = "Test.Back"}));
        CHECK(!run.Objectives().at("One").Complete());
        run.SetProgressValue("One", 1);
        CHECK(!run.HandleEvent(visit));
        CHECK(run.HandleEvent(visit) && run.Current() == "Done");

        auto& route = goals.phases.at("A").transitions.front();
        route.matchAny = true;
        route.conditions.erase(route.conditions.begin() + 1);
        run.Start(goals);
        CHECK(run.HandleEvent(visit) && run.Current() == "Special");
        // 全達成と同時に成立した場合も、通常遷移を先頭に置けば優先できる。
        route.matchAny = false;
        route.conditions.resize(1);
        route.conditions.front().key = "Two";
        run.Start(goals);
        CHECK(!run.HandleEvent(visit));
        CHECK(run.HandleEvent(visit) && run.Current() == "Special");
    }
    {
        PhaseDesc goals;
        goals.initial = "A";
        goals.phases["B"] = {};
        goals.phases["A"].transitions = {
            {"B", {"Character.Died", {}, 2}, "Two"},
            {"B", {"Character.Died", {{"role","Enemy"}}}, "One"}
        };
        PhaseController run;
        run.Start(ParsePhases(PhasesJson(goals)));
        CHECK(!run.HandleEvent(death));
        CHECK(run.Objectives().at("One").Complete());
        CHECK(run.Objectives().at("Two").current == 1);
        run.Start(goals);
        CHECK(!run.HandleEvent(death));
        CHECK(run.HandleEvent(death));
        CHECK(run.Objectives().empty());
    }
    {
        PhaseDesc plan;
        plan.initial = "A";
        plan.phases["A"].SetState("Camp", SpawnerState::Once);
        plan.phases["B"].SetState("Camp", SpawnerState::Once);
        plan.phases["A"].transitions = {{"B", {"Test.Next"}}};
        plan.phases["B"].transitions = {{"C", {"Character.Died"}, "Clear", "Camp"}};
        plan.phases["C"] = {};
        PhaseController run;
        run.Start(plan);
        run.RegisterSpawn("Camp", 1, 2);
        auto kill = death;
        kill.source.instanceId = 1;
        CHECK(!run.HandleEvent(kill));
        CHECK(run.HandleEvent({.name = "Test.Next"}));
        CHECK(run.Objectives().at("Clear").current == 1);
        run.UpdateObjectives(2.f);
        CHECK(run.MissingGroup(2.f) == "Camp");
        run.RegisterSpawn("Camp", 2, 2);
        run.UpdateObjectives(0.1f);
        CHECK(run.MissingGroup(2.f).empty());
        kill.source.instanceId = 2;
        CHECK(run.HandleEvent(kill));
        run.Start(plan, "B");
        CHECK(run.Objectives().at("Clear").spawned == 0);
        plan.phases["A"].transitions.front().next = "Hold";
        plan.phases["Hold"].SetState("Camp", SpawnerState::Paused);
        plan.phases["Hold"].transitions = {{"B", {"Test.Resume"}}};
        run.Start(plan);
        run.RegisterSpawn("Camp", 2, 1);
        CHECK(run.HandleEvent({.name = "Test.Next"}));
        CHECK(run.HandleEvent({.name = "Test.Resume"}));
        CHECK(!run.HandleEvent(kill, false));
        CHECK(run.Objectives().at("Clear").Complete());
        CHECK(run.HandleEvent({.name = "Phase.Entered"}));
        CHECK(run.Current() == "C");
        plan.phases["Hold"].SetState("Camp", SpawnerState::Inactive);
        run.Start(plan);
        run.RegisterSpawn("Camp", 2, 1);
        CHECK(run.HandleEvent({.name = "Test.Next"}));
        CHECK(run.HandleEvent({.name = "Test.Resume"}));
        CHECK(!run.HandleEvent(kill));
        CHECK(run.Objectives().at("Clear").spawned == 0);
    }
    PhaseDesc doc;
    doc.initial = "Evening";
    doc.phases["Evening"].time = PhaseTime{18,30,2.5f};
    doc.phases["Evening"].weather = toy::WeatherType::RAIN;
    doc.phases["Evening"].weatherFadeSec = 2.5f;
    doc.phases["Default"].weatherFadeSec = 10.f;
    doc.phases["Snow"].weather = toy::WeatherType::SNOW;
    doc.phases["Evening"].bgm = SceneAudioDesc{.mode = BGMMode::Stop};
    doc.phases["Snow"].bgm = SceneAudioDesc{};
    CHECK(ParsePhases(PhasesJson(doc)) == doc);
    for (float seconds : {-1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        auto invalid = doc;
        invalid.phases["Snow"].weatherFadeSec = seconds;
        try
        {
            PhasesJson(invalid);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    for (const auto invalid : {PhaseTime{24,0,0}, PhaseTime{12,60,0}, PhaseTime{12,0,-1}})
    {
        doc.phases["Evening"].time = invalid;
        bool rejected = false;
        try { doc.Validate(); }
        catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected);
    }

    toy::TimeOfDaySystem clock;
    clock.SetRunning(false);
    clock.TransitionTo(23,30,0);
    CHECK(clock.GetHour() == 23 && clock.GetMinute() == 30);
    clock.TransitionTo(0,30,2);
    clock.Update(1);
    CHECK(clock.GetHour() == 0 && clock.GetMinute() == 0);
    clock.TransitionTo(22,0,2);
    clock.Update(1);
    CHECK(clock.GetHour() == 23);
    clock.Update(2);
    CHECK(clock.GetHour() == 22 && clock.GetGameTime().day == 1 && !clock.IsRunning());
    clock.SetRunning(true);
    clock.Update(1);
    CHECK(clock.GetMinute() == 1);

    for (const std::string scene : {"Field", "Snow", "Mountain"})
    {
        auto document = ReadPhases("Game/OniTaiji/KitGear/Scenes/" + scene + "/Phases.json");
        PhaseController controller;
        controller.Start(document, "Revisit");
        const Event purified{.name = "OniTaiji.RegionPurified"};
        CHECK(!controller.HandleEvent(purified));
        for (int count : {1, 2, 3})
        {
            controller.SetProgressValue("PurifiedRegions", count);
            CHECK(controller.HandleEvent(purified) == (count == 3));
        }
        CHECK(controller.AdvanceScenario(0.f) == "PeachResonance");
        CHECK(!controller.AdvanceScenario(1.f));
        CHECK(controller.HandleEvent({.name = "Scenario.Finished", .payload = {{"eventID", "PeachResonance"}}}));
        CHECK(controller.Current() == "Revisit");

        auto& routes = document.phases.at("Revisit").transitions;
        routes.front().conditions.push_back({"Skip", ProgressCondition::Comparison::Unset});
        routes.push_back({"MasterEvent", routes.front().when});
        controller.Start(document, "Revisit");
        CHECK(controller.HandleEvent(purified) && controller.Current() == "MasterEvent");
        controller.SetProgressValue("Skip", 0);
        controller.Start(document, "Revisit");
        CHECK(controller.HandleEvent(purified) && controller.Current() == "PeachResonance");
        routes.front().matchAny = true;
        controller.SetProgressValue("PurifiedRegions", 1);
        controller.Start(ParsePhases(PhasesJson(document)), "Revisit");
        CHECK(controller.HandleEvent(purified) && controller.Current() == "PeachResonance");
    }
    {
        PhaseHistory history;
        PhaseController controller;
        auto document = ParsePhases(R"({"initial":"A","phases":{"A":{"type":"Gameplay","transitions":[
            {"event":"Test.Step","count":2,"next":"B","all":[
                {"key":"Score","op":"AtLeast","value":2},
                {"objective":"Seen","complete":true}]},
            {"event":"Test.Step","objective":"Seen","next":"C"},
            {"event":"Test.Other","objective":"Other","next":"C"}]},"B":{"type":"Gameplay"},"C":{"type":"Gameplay"}}})");
        controller.Start(document, "A", {{"Score", {{{"Test.Step"}}}}});
        const Event step{.name = "Test.Step"};
        auto send = [&](bool same)
        {
            auto& row = history.Append("Room", step);
            return controller.HandleEvent(step, same, &row.decision);
        };
        CHECK(!send(false));
        CHECK(history.Records().back().decision.status == PhaseDecision::Status::PreviousPhase);
        CHECK(!controller.ProgressValue("Score"));
        CHECK(!send(true));
        const auto& blocked = history.Records().back().decision;
        CHECK(blocked.before.empty() && blocked.state.values.at("Score") == 1);
        CHECK(blocked.state.objectives.at("Seen").Complete());
        CHECK(!blocked.state.routes.front().conditionsMet);
        CHECK(blocked.state.routes.front().actual.at(0) == 1 && blocked.state.routes.front().actual.at(1) == 1);
        CHECK(!send(true));
        CHECK(history.Records().back().decision.state.routes.front().hits == 1);
        CHECK(send(true));
        const auto& passed = history.Records().back().decision;
        CHECK(passed.selected == 0 && passed.state.phase == "A");
        CHECK(passed.state.routes.front().hits == 2 && passed.state.routes.front().conditionsMet);
        CHECK(passed.before.at("Score") == 2 && passed.state.values.at("Score") == 3);
        CHECK(controller.Inspect().phase == "B" && controller.Inspect().objectives.empty());
        CHECK(blocked.state.phase == "A" && blocked.state.values.at("Score") == 1);
        for (size_t i = 0; i < PhaseHistory::kCapacity; ++i)
        {
            history.Append("Room", step);
        }
        CHECK(history.Records().size() == PhaseHistory::kCapacity && history.Records().front().number == 5);
        history.Clear();
        CHECK(history.Records().empty());
    }
    CheckField("Field", "MasterTalk");
    CheckField("Snow", "SnowMasterTalk");
    {
        const auto mountain = ReadPhases("Game/OniTaiji/KitGear/Scenes/Mountain/Phases.json");
        for (const auto& [id, phase] : mountain.phases)
        {
            CHECK(phase.Present("MountainGuardian") == (id == "Revisit" || id == "PeachResonance"));
        }
        CHECK(ParsePhases(PhasesJson(mountain)) == mountain);
        PhaseController phases;
        phases.Start(mountain);
        CHECK(phases.State()->Spawner("SarukichiBoss") == SpawnerState::Inactive);
        CHECK(phases.State()->Present("Master") && !phases.HandleEvent(death));
        CHECK(!phases.HandleEvent({.name = "OniTaiji.StartMountainDuel"}));
        for (const auto* id : {"UpperFire", "UpperFire", "MiddleFire", "LowerFire"})
        {
            phases.HandleEvent({.name = "Interaction.Activated", .payload = {{"placementId", id}}});
        }
        CHECK(phases.Current() == "Exploration");
        CHECK(phases.HandleEvent({.name = "OniTaiji.PeachSecured"}));
        CHECK(phases.Current() == "SummitReady");
        CHECK(phases.HandleEvent({.name = "OniTaiji.StartMountainDuel"}));
        CHECK(!phases.State()->Present("Master"));
        CHECK(phases.State()->Spawner("SarukichiBoss") == SpawnerState::Once);
        CHECK(phases.State()->Spawner("LowerPath") == SpawnerState::ExitStage);
        CHECK(phases.State()->Spawner("UpperPath") == SpawnerState::ExitStage);
        CHECK(!phases.HandleEvent({.name = "Character.Exited", .payload = {{"role", "Enemy"}}}));
        CHECK(!phases.HandleEvent(death));
        CHECK(phases.HandleEvent({.name = "OniTaiji.GuardianDefeated"}));
        CHECK(phases.Current() == "MasterEvent" && phases.State()->Present("Master"));
        CHECK(!phases.HandleEvent({.name = "OniTaiji.StartMountainDuel"}));
    }
    for (const auto* invalid : {R"({"initial":"A","phases":{"A":{}}})",
                                R"({"initial":"A","phases":{"A":{"type":"Battle"}}})"})
    {
        try
        {
            ParsePhases(invalid);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    auto ordered = ParsePhases(R"({"initial":"A","phases":{"A":{"type":"Gameplay","transitions":[
        {"event":"Test.Z","next":"A"},{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"},{"event":"Test.A","next":"A"}]}}})");
    ordered.phases.at("A").SetState("Guide", NPCState::ExitStage);
    CHECK(!ordered.phases.at("A").Present("Guide"));
    ordered.Rename("A", "Loop");
    CHECK(ParsePhases(PhasesJson(ordered)) == ordered);
    CHECK(ordered.phases.at("Loop").transitions[1].when.count == 2);
    PhaseDesc invalidCode;
    invalidCode.initial = "A";
    invalidCode.phases["A"].transitions.push_back({"Missing", {"Test.Next"}});
    try
    {
        invalidCode.Validate();
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    PhaseController phases;
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"type":"Story","transitions":[{"event":"Test.Next","next":"B"}]},
        "B":{"type":"Cutscene","spawners":{"Boss":"Once"},"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":1,"next":"A"}]}
    }})"));
    try
    {
        phases.Start(invalidCode);
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    CHECK(phases.Current() == "A");
    CHECK(phases.CurrentType() == PhaseType::Story);
    CHECK(ParsePhases(PhasesJson(phases.Desc())) == phases.Desc());
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Inactive);
    for (auto scope : {EventScope::Self, EventScope::Target, EventScope::Broadcast})
        CHECK(!phases.HandleEvent({.name="Test.Next", .scope=scope}));
    CHECK(phases.HandleEvent({.name="Test.Next", .scope=EventScope::Phase}));
    CHECK(!phases.HandleEvent({.name="Test.Next"}));
    CHECK(phases.CurrentType() == PhaseType::Cutscene);
    CHECK(phases.State()->Spawner("Boss") == SpawnerState::Once);
    phases.HandleEvent(death);
    CHECK(phases.Current() == "A");
    // A に再入場したときに未達の条件の回数もリセットする。
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"type":"Gameplay","transitions":[{"event":"Character.Died","count":2,"next":"B"},
                            {"event":"Test.Reset","next":"A"}]},"B":{"type":"Gameplay"}}})"));
    CHECK(!phases.HandleEvent(death));
    CHECK(phases.HandleEvent({.name="Test.Reset"}));
    CHECK(!phases.HandleEvent(death));
    CHECK(phases.HandleEvent(death) && phases.Current() == "B");
    // 入場待ちの台本は退場時に破棄し、再入場では遅延を最初から計る。
    phases.Start(ParsePhases(R"({"initial":"A","phases":{
        "A":{"type":"Gameplay","events":[{"trigger":"PhaseStart","scenario":"Intro","delay":1}],
             "transitions":[{"event":"Test.Next","next":"B"}]},
        "B":{"type":"Gameplay","transitions":[{"event":"Test.Back","next":"A"}]}}})"));
    CHECK(!phases.AdvanceScenario(.5f));
    CHECK(phases.HandleEvent({.name="Test.Next"}));
    CHECK(!phases.AdvanceScenario(2.f));
    CHECK(phases.HandleEvent({.name="Test.Back"}));
    CHECK(!phases.AdvanceScenario(.5f));
    CHECK(phases.AdvanceScenario(.5f) == "Intro");
    CHECK(!phases.AdvanceScenario(1.f));
    for (const auto* invalid : {
        R"({"transitions":[{"event":"Test.A","all":[{"objective":"Missing","complete":false}],"next":"A"}]})",
        R"({"transitions":[{"event":"Test.A","all":[{"objective":"Goal","key":"Goal","complete":true}],"next":"A"}]})",
        R"({"transitions":[{"objective":"","event":"Test.A","next":"A"}]})",
        R"({"transitions":[{"objective":"X","event":"Test.A","next":"A"},{"objective":"X","event":"Test.B","next":"A"}]})",
        R"({"spawners":{"Camp":"Once"},"transitions":[{"objective":"X","spawner":"Camp","event":"Character.Died","next":"A"}]})",
        R"({"spawners":{"Camp":"Active"},"transitions":[{"objective":"X","spawner":"Camp","event":"Character.Died","next":"A"}]})",
        R"({"transitions":[{"objective":"X","spawner":"Unknown","event":"Character.Died","next":"A"}]})",
        R"({"events":[{"trigger":"PhaseStart","scenario":"Intro","delay":-1}]})",
        R"({"events":[{"trigger":"PhaseStart","scenario":"Intro"},{"trigger":"PhaseStart","scenario":"Intro"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":false},"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Monster"},"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"typo":"Enemy"},"next":"A"}]})",
        R"({"transitions":[{"signal":"Next","next":"A"}]})",
        R"({"transitions":[{"enemyDefeats":10,"next":"A"}]})",
        R"({"transitions":[{"event":"Test.S","next":"A"},{"event":"Test.S","next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"},{"event":"Character.Died","filter":{"role":"Enemy"},"count":2,"next":"A"}]})",
        R"({"transitions":[{"event":"Character.Died","filter":{"role":"Enemy"},"count":0,"next":"A"}]})",
        R"({"transitions":[{"event":"Test.Next","next":"Missing"}]})",
        R"({"spawners":{"Boss":"Present"}})",
        R"({"npcs":{"Master":"Active"}})",
        R"({"npcs":{"Master":"Present"},"events":[{"trigger":"Talk","target":"Master","scenario":"Intro","playerRole":"Hero","prompt":"Hi"}]})",
        R"({"npcs":{"Master":"Present"},"events":[{"trigger":"Interaction","target":"Master","enabled":false,"scenario":"Intro"}]})",
        R"({"npcs":{"Master":"Present"},"events":[{"trigger":"Interaction","target":"Master","enabled":true,"scenario":"Intro"}]})",
        R"({"npcs":{"Master":"Present"},"events":[{"trigger":"SceneSlot","event":"Attack.Hit","placementId":"Master","playerRole":"Hero","action":"StartScenario","scenario":"Intro"}]})",
        R"({"interactions":{"Master":true}})",
        R"({"spawners":{"BadID":"Active"}})",
        R"({"onExit":[{"type":"StartSpawner"}]})",
        R"({"weather":"UNKNOWN"})",
        R"({"weatherFadeSec":-1})",
        R"({"weatherFadeSec":"1"})",
        R"({"weatherFadeSec":true})",
        R"({"bgm":{"mode":"Play"}})",
        R"({"bgm":{"mode":"Play","file":"BGM/song.ogg","volume":2}})",
        R"({"bgm":{"mode":"Unknown"}})",
        R"({"time":{"hour":12.5}})",
        R"({"onEnter":[{"type":"SpawnNPC","target":"Master"}]})",
        R"({"onEnter":[{"type":"StopSpawner"}]})"})
    {
        try
        {
            auto d = ParsePhases(std::string(R"({"initial":"A","phases":{"A":)") + std::string(invalid).insert(1, R"("type":"Gameplay",)") + "}}");
            d.ValidateReferences({"Boss"}, {"Master"}, [](const auto& id) { return id == "Intro"; });
            CHECK(false);
        }
        catch (const std::invalid_argument&) {}
    }
}
