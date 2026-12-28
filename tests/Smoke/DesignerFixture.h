#pragma once

#include "KitCharacter/Behavior/BehaviorJson.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include <filesystem>
#include <fstream>

// Only Designer tests offer Lua alternatives to the native sample.
inline void InstallDesignerScripts(toy::kit::runtime::CharacterRegistry& registry)
{
    for (const std::string name : {"Welcome", "Patrol", "Courier"})
    {
        registry.behaviors.at("StarRelay." + name).script = "GameBehaviorScripts/" + name + ".lua";
    }
}

inline void CreateDesignerFixture(const std::filesystem::path& game)
{
    namespace fs = std::filesystem;
    const auto source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/Designer";
    const auto studio = game / "KitGear";
    fs::create_directories(game);
    fs::copy(source, studio, fs::copy_options::recursive);
    fs::create_directories(studio / "Scripts/Behaviors");
    fs::copy(source.parent_path() / "DesignerScripts/Behaviors", studio / "Scripts/GameBehaviors", fs::copy_options::recursive);
    using Registry = toy::kit::runtime::CharacterRegistry;
    // Load the application module before adding the test implementations.
    Registry::Catalog("StarRelay");
    Registry::AddModule("StarRelay", InstallDesignerScripts);
    fs::create_directory(studio / "Generated");
    std::ofstream(studio / "Generated/CharacterAPI.json")
        << CharacterAPIJson(toy::kit::runtime::CharacterRegistry::Catalog("StarRelay"), "StarRelay");
}
