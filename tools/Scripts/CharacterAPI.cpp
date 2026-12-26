#include "KitCharacter/CharacterAPIExporter.h"
#include "KitStudio/DirectorySettingsJson.h"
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
    // CLI の出力先と同じ定義ルートにある作品設定を生成時にも反映する。
    const auto output = std::filesystem::absolute(argv[2]).lexically_normal();
    const auto root = output.parent_path();
    auto directories = toy::kit::LoadDirectorySettings(root / "Settings.json").Directories(root);
    directories[toy::kit::DefinitionPaths::Generated] = output.filename();
    const toy::kit::DefinitionPaths paths(root, {root, std::move(directories)});
    const bool found = check ? toy::kit::CharacterAPIExporter::Verify(argv[1], paths)
                             : toy::kit::CharacterAPIExporter::Export(argv[1], paths);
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
