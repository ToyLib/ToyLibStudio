#pragma once
#include "TestSupport.h"
#include "KitCharacter/CharacterRuntime.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include "../../Game/StarRelay/Scenes/SceneChecks.h"

inline void CheckRelayDelivery(toy::Application& app)
{
    using namespace toy::kit;
    using namespace game_entry::StarRelay;
    const auto assets = app.GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
    const auto master = character::LoadForRole(app, "Studio/Characters/Master.json", character::CharacterRole::NPC);
    CHECK(master && master->behaviorId == "Receptionist");
    runtime::Registry registry;
    RegisterDelivery(registry, assets);
    auto target = std::make_unique<Character>(&app, character::MakeNPCDesc(*master));
    target->SetPosition(Vector3(5, 0, 0));
    runtime::CharacterRuntime npc(&app, *master, {}, target.get(), std::move(registry));
    const auto& states = npc.Machine();
    auto tick = [&] { npc.Update(.016f); };
    tick();
    CHECK(states.Current() == "Waiting");
    target->SetPosition(Vector3(DeliveryRadius, 0, 0));
    tick();
    CHECK(states.Current() == "Greeting" && npc.GetBody().GetForward().x > .99f);
    target->SetPosition(Vector3(0, 0, 2));
    tick();
    CHECK(npc.GetBody().GetForward().z > .99f);
    for (int i = 0; i < 100; ++i) tick();
    target->SetPosition(Vector3(-2, 0, 0));
    tick();
    CHECK(npc.GetBody().GetForward().z > .99f);
    target->SetPosition(Vector3(-5, 0, 0));
    tick();
    CHECK(states.Current() == "Waiting");
    target->SetPosition(Vector3(-2, 0, 0));
    tick();
    CHECK(states.Current() == "Greeting" && npc.GetBody().GetForward().x < -.99f);
    target.reset();
    tick();
    CHECK(states.Current() == "Waiting");
}
