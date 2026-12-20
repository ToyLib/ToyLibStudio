#pragma once

#include <filesystem>

// Use the linked StarRelay module and its Lua implementations, but edit only test documents.
inline void CreateDesignerFixture(const std::filesystem::path& game)
{
    namespace fs = std::filesystem;
    const auto source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/Designer";
    const auto studio = game / "Studio";
    fs::create_directories(game);
    fs::copy(source, studio, fs::copy_options::recursive);
    fs::create_directories(studio / "Scripts/Behaviors");
    for (const auto* name : {"Welcome.lua", "Patrol.lua", "Courier.lua"})
    {
        fs::copy_file(fs::path("Game/StarRelay/Studio/Scripts/Behaviors") / name,
                      studio / "Scripts/Behaviors" / name);
    }
    fs::create_directory(studio / "Generated");
    fs::copy_file("Game/StarRelay/Studio/Generated/CharacterAPI.json", studio / "Generated/CharacterAPI.json");
}
