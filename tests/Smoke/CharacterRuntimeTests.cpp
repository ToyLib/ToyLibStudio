#include "KitCharacter/CharacterRuntime.h"
#include "TestSupport.h"
#include "KitCharacter/AttackAction.h"
#include "KitCharacter/ResidentActions.h"
using namespace toy::kit::runtime;

int main()
{
    using namespace toy::kit::character;
    for (const auto* name : {"Toby", "Master"})
    {
        const auto data = ReadCharacter(std::filesystem::path("Game/StarRelay/Studio/Characters") /
                                        (std::string(name) + ".json"));
        auto copy = ParseCharacter(CharacterJson(data));
        CHECK(!copy.stateGraph.empty() && copy.stateGraph == data.stateGraph);
        auto legacy = CharacterJson(data);
        legacy.insert(legacy.find('{') + 1, R"("actions":["Obsolete"],)");
        CHECK(CharacterJson(ParseCharacter(legacy)) == CharacterJson(data));
        CHECK(CharacterJson(copy).find("\"actions\"") == std::string::npos);
        copy.behavior.flee.moveSpeed = 8.75f;
        CHECK(ParseCharacter(CharacterJson(copy)).behavior.flee.moveSpeed == 8.75f);
    }
    AbilityResource magic{toy::kit::ResourcePool(25), {}};
    CHECK(!magic.TryUse(10, 2, [] { return false; }));
    CHECK(magic.pool.Value() == 25 && magic.cooldown.IsReady());
    CHECK(!magic.TryUse(26, 2, [] { CHECK(false); return true; }));
    CHECK(magic.TryUse(10, 2, [] { return true; }));
    CHECK(!magic.TryUse(10, 4, [] { CHECK(false); return true; }));
    CHECK(magic.pool.Value() == 15);
    magic.cooldown.Update(2);
    CHECK(magic.TryUse(15, 4, [] { return true; }));
    CHECK(magic.pool.Value() == 0);
    CharacterRegistry registration;
    registration.RegisterBehavior<Behavior>("Test.Wait", {});
    try { registration.RegisterBehavior<Behavior>("Test.Wait", {}); CHECK(false); }
    catch (const std::invalid_argument&) {}
    ActionSpec test{"Test.Action", "test", [](auto&, const auto&){ return true; }};
    registration.RegisterAction(test);
    try { registration.RegisterAction(test); CHECK(false); }
    catch (const std::invalid_argument&) {}
    CharacterData npc;
    npc.stateGraph = "Probe";
    npc.role = CharacterRole::NPC;
    StateGraph graph{"Probe", "Wait", {{"Wait","Test.Wait",{},{}}, {"Later","Test.Wait",{},{}}}, {}};
    registration.behaviors.at("Test.Wait").requiredActions = {"Test.Action", "Test.Action"};
    registration.Validate(npc, graph);
    const auto users = registration.CollectActionUsers(graph);
    CHECK(users.size() == 1 && users.at("Test.Action") == std::vector<std::string>({"Wait","Later"}));
    registration.actions.at("Test.Action").playerOnly = true;
    try { registration.Validate(npc, graph); CHECK(false); }
    catch (const std::invalid_argument& e) { CHECK(std::string(e.what()).find("player-only") != std::string::npos); }
    npc.role = CharacterRole::Player;
    registration.Validate(npc, graph);
    CharacterStateMachine machine;
    std::vector<std::pair<std::string, Phase>> events;
    machine.Start("Patrol", {"Patrol","Battle","Event","Talk","Dead"},
                  [&](auto id, auto phase) { events.emplace_back(id, phase); });
    machine.Advance(2);
    CHECK(!machine.Apply({Operation::Pop, {}}));
    CHECK(!machine.Apply({Operation::Change, "Missing"}));
    CHECK(machine.Apply({Operation::Push, "Event"}));
    machine.Advance(1);
    CHECK(machine.Apply({Operation::Push, "Talk"}));
    CHECK(!machine.Apply({Operation::Push, "Patrol"}));
    CHECK(machine.Apply({Operation::Pop, {}}));
    CHECK(machine.Current() == "Event" && machine.Elapsed() == 1);
    CHECK(machine.Apply({Operation::Pop, {}}));
    CHECK(machine.Current() == "Patrol" && machine.Elapsed() == 2);
    CHECK(events.size() == 9 && events[1].second == Phase::Suspend && events.back().second == Phase::Resume);
    CHECK(machine.Apply({Operation::Change, "Battle"}));
    CHECK(machine.Elapsed() == 0);
    CHECK(machine.Apply({Operation::Push, "Event"}));
    CHECK(machine.Apply({Operation::Reset, "Dead"}));
    CHECK(machine.Depth() == 1 && machine.Current() == "Dead");
    CHECK(!machine.Apply({Operation::Pop, {}}));
    CHECK(events[13] == std::make_pair(std::string("Event"), Phase::Exit));
    CHECK(events[14] == std::make_pair(std::string("Battle"), Phase::Exit));
    machine.Stop();
    machine.Stop();
    CHECK(events.size() == 17);
}
