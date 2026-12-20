#pragma once

#include "KitCharacter/CharacterRegistry.h"
#include <filesystem>
#include <fstream>

// Use the linked StarRelay module and its Lua implementations, but edit only test documents.
inline void CreateDesignerFixture(const std::filesystem::path& game)
{
    namespace fs = std::filesystem;
    const auto source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/Designer";
    const auto studio = game / "KitGear";
    fs::create_directories(game);
    fs::copy(source, studio, fs::copy_options::recursive);
    fs::create_directories(studio / "Scripts/Behaviors");
    fs::create_directories(game / "Scripts/Behaviors");
    for (const auto* name : {"Welcome.lua", "Patrol.lua", "Courier.lua"})
    {
        fs::copy_file(fs::path("Game/StarRelay/Scripts/Behaviors") / name,
                      game / "Scripts/Behaviors" / name);
    }
    fs::create_directory(studio / "Generated");
    std::ofstream(studio / "Generated/CharacterAPI.json")
        << toy::kit::runtime::CharacterRegistry::Catalog("StarRelay").Metadata("StarRelay");
}
