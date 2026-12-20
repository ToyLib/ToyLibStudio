#include "KitCharacter/CharacterRegistry.h"
#include <fstream>
#include <iostream>

int main(int argc, char** argv) try
{
    if (argc != 4) return 2;
    const std::string_view mode(argv[3]);
    const bool check = mode == "--check" || mode == "--check-if-present";
    const bool optional = mode == "--write-if-present" || mode == "--check-if-present";
    if (!check && !optional && mode != "--write") return 2;
    const auto catalog = toy::kit::runtime::CharacterRegistry::TryCatalog(argv[1]);
    if (!catalog)
    {
        if (!optional) throw std::invalid_argument(std::string("No character modules: ") + argv[1]);
        std::cout << "Skipping character API (no modules): " << argv[1] << '\n';
        return check ? 77 : 0;
    }
    const std::filesystem::path dir(argv[2]);
    auto write = [&](const char* name, const std::string& text) {
        auto path = dir / name;
        std::ifstream input(path);
        if (input && std::string(std::istreambuf_iterator<char>(input), {}) == text) return true;
        if (check) { std::cerr << "Stale API: " << path << '\n'; return false; }
        std::filesystem::create_directories(dir);
        std::ofstream output(path);
        return bool(output << text << std::flush);
    };
    return write("CharacterAPI.json", catalog->Metadata(argv[1])) &&
           write("BehaviorAPI.lua", catalog->LuaAnnotations()) ? 0 : 1;
}
catch (const std::exception& error)
{
    std::cerr << "CharacterAPI: " << error.what() << '\n';
    return 1;
}
