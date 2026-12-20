#include "KitCharacter/CharacterAPIExporter.h"
#include <stdexcept>
#include <string_view>
#include <iostream>

int main(int argc, char** argv) try
{
    if (argc != 4)
    {
        return 2;
    }
    const std::string_view mode(argv[3]);
    const bool check = mode == "--check" || mode == "--check-if-present";
    const bool optional = mode == "--write-if-present" || mode == "--check-if-present";
    if (!check && !optional && mode != "--write")
    {
        return 2;
    }
    const bool found = check ? toy::kit::CharacterAPIExporter::Verify(argv[1], argv[2])
                             : toy::kit::CharacterAPIExporter::Export(argv[1], argv[2]);
    if (!found)
    {
        if (!optional)
        {
            throw std::invalid_argument(std::string("No character modules: ") + argv[1]);
        }
        std::cout << "Skipping character API (no modules): " << argv[1] << '\n';
        return check ? 77 : 0;
    }
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << "CharacterAPI: " << error.what() << '\n';
    return 1;
}
