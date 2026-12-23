#pragma once
#include "TestSupport.h"
#include "KitCharacter/CharacterRuntime.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"

inline void CheckRelayDelivery(toy::Application& app)
{
    using namespace toy::kit;
    using namespace game_entry::StarRelay;
    const auto master = MakeMaster();
    CHECK(master.stateGraph.empty());
    CHECK(master.UsesAgentMovement() && master.turnSpeedDegPerSec == 720.f);
    auto registry = runtime::CharacterRegistry::ForRuntime(*app.GetAssetManager(), master);
    CHECK(registry.GraphId(master) == "Receptionist");
    // The definition is shared. Reject an incompatible character before entering Waiting.
    auto invalid = registry;
    invalid.behaviors.at("StarRelay.Welcome").requiredActions.push_back("Missing.Action");
    bool rejected = false;
    try
    {
        runtime::CharacterRuntime incomplete(&app, master, {}, nullptr, invalid);
    }
    catch (const std::runtime_error& e)
    {
        rejected = std::string_view(e.what()).find("Greeting: missing action Missing.Action") != std::string_view::npos;
    }
    CHECK(rejected);
    auto target = std::make_unique<Character>(&app, character::MakeNPCCreateInfo(master));
    target->SetPosition(Vector3(10, 0, 0));
    {
        auto patrol = registry;
        patrol.assignments.at(master.id) = "ReceptionistPatrol";
        runtime::CharacterRuntime guard(&app, master, {}, target.get(), std::move(patrol));
        auto advance = [&](int frames) {
            for (int i = 0; i < frames; ++i)
            {
                guard.Update(.016f);
            }
        };
        advance(180);
        CHECK(guard.Machine().Current() == "Waiting");
        advance(20);
        CHECK(guard.Machine().Current() == "Patrol");
        advance(65);
        CHECK(guard.GetBody().GetPosition().x > 1.9f);
        advance(185);
        CHECK(guard.Machine().Current() == "Waiting");
        advance(190);
        CHECK(guard.Machine().Current() == "Patrol");
        target->SetPosition(guard.GetBody().GetPosition() + Vector3(2, 0, 0));
        advance(1);
        CHECK(guard.Machine().Current() == "Greeting");
    }
    target.reset();
    // 同じ登録内容で C++ と Lua の出迎えを比較する。作品のファイルは変更しない。
    for (const auto* language : {"C++", "Lua"})
    {
        auto guest = std::make_unique<Character>(&app, character::MakeNPCCreateInfo(master));
        guest->SetPosition(Vector3(5, 0, 0));
        auto graph = registry.nativeGraphs.at("Receptionist");
        graph.states.at(1).implementation = language;
        runtime::CharacterRuntime npc(&app, master, {}, guest.get(), registry, &graph);
        const auto& states = npc.Machine();
        CHECK(npc.GetBody().GetAgentMove());
        auto tick = [&] {
            npc.Update(.016f);
            app.GetActorManager()->Update(.016f, false);
        };
        auto turn = [&] {
            tick();
            CHECK(states.Current() == "Greeting");
            const auto forward = npc.GetBody().GetForward();
            CHECK(std::abs(forward.x) > .1f && std::abs(forward.x) < .99f);
            for (int i = 1; i < 8; ++i) tick();
        };
        tick();
        CHECK(states.Current() == "Waiting");
        guest->SetPosition(Vector3(DeliveryRadius, 0, 0));
        turn();
        CHECK(states.Current() == "Greeting" && npc.GetBody().GetForward().x > .99f);
        guest->SetPosition(Vector3(0, 0, 2));
        turn();
        CHECK(npc.GetBody().GetForward().z > .99f);
        for (int i = 0; i < 100; ++i)
        {
            tick();
        }
        guest->SetPosition(Vector3(-2, 0, 0));
        tick();
        CHECK(npc.GetBody().GetForward().z > .99f);
        guest->SetPosition(Vector3(-5, 0, 0));
        tick();
        CHECK(states.Current() == "Waiting");
        guest->SetPosition(Vector3(-2, 0, 0));
        turn();
        CHECK(states.Current() == "Greeting" && npc.GetBody().GetForward().x < -.99f);
        guest.reset();
        tick();
        CHECK(states.Current() == "Waiting");
    }
}
