#include "KitCharacter/CharacterRuntime.h"
#include <fstream>
#include <iostream>

int main(int argc, char** argv) try
{
    if (argc != 4) return 2;
    const auto catalog = toy::kit::runtime::CharacterRegistry::Catalog(argv[1]);
    const std::filesystem::path dir(argv[2]);
    const bool check = std::string_view(argv[3]) == "--check";
    auto write = [&](const char* name, const std::string& text) {
        auto path = dir / name;
        std::ifstream input(path);
        if (input && std::string(std::istreambuf_iterator<char>(input), {}) == text) return true;
        if (check) { std::cerr << "Stale API: " << path << '\n'; return false; }
        std::filesystem::create_directories(dir);
        std::ofstream output(path);
        return bool(output << text << std::flush);
    };
    return write("CharacterAPI.json", catalog.Metadata(argv[1])) &&
           write("BehaviorAPI.lua", catalog.LuaAnnotations()) ? 0 : 1;
}
catch (const std::exception& error)
{
    std::cerr << "CharacterAPI: " << error.what() << '\n';
    return 1;
}
