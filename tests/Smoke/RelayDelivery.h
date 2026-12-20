#pragma once
#include "KitStudio/StudioPaths.h"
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
    CHECK(master && master->stateGraph == "Receptionist");
    runtime::CharacterRegistry registry;
    RegisterDelivery(registry, assets);
    registry.LoadScripts(toy::kit::StudioPaths::Base(*app.GetAssetManager()));
    // The definition is shared. Reject an incompatible character before entering Waiting.
    auto invalid = registry;
    invalid.behaviors.at("StarRelay.Welcome").requiredActions.push_back("Missing.Action");
    bool rejected = false;
    try { runtime::CharacterRuntime incomplete(&app, *master, {}, nullptr, invalid); }
    catch (const std::runtime_error& e)
    {
        rejected = std::string_view(e.what()).find("Greeting: missing action Missing.Action") != std::string_view::npos;
    }
    CHECK(rejected);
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
