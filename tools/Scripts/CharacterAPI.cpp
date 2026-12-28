#include "../../Game/ProjectData.h"
#include "KitCharacter/Module/CharacterAPIExporter.h"
#include "Utils/JsonHelper.h"
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
namespace fs = std::filesystem;
using toy::kit::DefinitionPaths;
using toy::kit::CharacterAPIExporter;

// オフライン監査でも実際の生成と同じマウント設定を使う。
void PrintPaths(const DefinitionPaths& paths)
{
    nlohmann::json result;
    const auto relative = [&](const fs::path& file) {
        return file.lexically_relative(paths.GameRoot()).generic_string();
    };
    for (auto folder : DefinitionPaths::Folders)
        result[folder] = relative(paths.Directory(folder));
    result["CharacterAPI"] = relative(paths.Resolve(DefinitionPaths::CharacterAPI()));
    result["BehaviorAPI"] = relative(paths.Resolve(DefinitionPaths::BehaviorAPI()));
    result["StandardBehaviors"] = relative(paths.Resolve(DefinitionPaths::StandardBehaviors()));
    result["StandardUtilities"] = relative(paths.Resolve(DefinitionPaths::StandardUtilities()));
    std::cout << result.dump() << '\n';
}
}

int main(int argc, char** argv) try
{
    if (argc < 3) return 2;
    const std::string_view mode(argv[2]);
    const bool build = mode == "--build-if-present";
    const bool check = mode == "--check" || mode == "--check-if-present";
    if (argc != (build ? 4 : 3) || (!check && !build && mode != "--write" && mode != "--paths"))
        return 2;

    auto project = fs::absolute(argv[1]).lexically_normal();
    if (!project.has_filename()) project = project.parent_path();
    if (!fs::is_directory(project)) throw std::invalid_argument("Missing project: " + project.string());
    const auto game = project.filename().string();
    const auto paths = game_entry::CatalogPaths(project, build ? fs::path(argv[3]) : fs::path{});
    if (mode == "--paths")
    {
        PrintPaths(paths);
        return 0;
    }
    // C++ のみの作品ではソース側にも一覧を生成する。
    if (build && paths.DataRoot() == project)
        CharacterAPIExporter::Export(game, game_entry::CatalogPaths(project));
    const bool found = check ? CharacterAPIExporter::Verify(game, paths) : CharacterAPIExporter::Export(game, paths);
    if (!found)
    {
        if (!build && mode != "--check-if-present")
            throw std::invalid_argument("No character modules: " + game);
        std::cout << "Skipping character API (no modules): " << game << '\n';
        return check ? 77 : 0;
    }
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << "CharacterAPI: " << error.what() << '\n';
    return 1;
}
