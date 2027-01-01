#include "KitCharacter/Behavior/BehaviorJson.h"
#include "KitCharacter/Module/CharacterAPIExporter.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace toy::kit {
namespace {
bool ProcessCatalog(const std::string& game, const DefinitionPaths& paths, bool verify)
{
    auto catalog = runtime::CharacterRegistry::TryCatalog(game);
    if (!catalog)
    {
        return false;
    }

    if (paths.DataRoot().empty())
    {
        throw std::invalid_argument("Missing definition root");
    }
    const auto process = [&](const std::filesystem::path& logical, const std::string& text) {
        const auto path = paths.RequireDefinitionFile(logical);
        {
            std::ifstream input(path, std::ios::binary);
            if (input && std::string(std::istreambuf_iterator<char>(input), {}) == text)
            {
                return;
            }
        }
        if (verify)
        {
            throw std::runtime_error("Stale API: " + path.string());
        }
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary);
        output << text;
        output.close();
        if (!output)
        {
            throw std::runtime_error("Cannot write API: " + path.string());
        }
    };
    const auto metadata = CharacterAPIJson(*catalog, game);
    // C++ API と個体別の技を区別する。Lua 補完には全キャラクターの技を含める。
    for (const auto& create : catalog->nativeCharacters)
    {
        runtime::CharacterRegistry local;
        local.Standard(create());
        catalog->actions.merge(local.actions);
    }
    const auto characters = paths.SourceDirectory(DefinitionPaths::Characters);
    if (std::filesystem::is_directory(characters))
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(characters))
        {
            if (entry.path().extension() != ".json" || !entry.is_regular_file())
            {
                continue;
            }
            paths.RequireJsonFile(DefinitionPaths::Characters, entry.path(), entry.path().stem().string());
            runtime::CharacterRegistry local;
            local.RegisterProject(game, character::ReadCharacter(entry.path()));
            catalog->actions.merge(local.actions);
        }
    }
    process(DefinitionPaths::CharacterAPI(), metadata);
    process(DefinitionPaths::BehaviorAPI(), BehaviorLuaAnnotations(*catalog));
    return true;
}
} // namespace

bool CharacterAPIExporter::Export(const std::string& game, const DefinitionPaths& paths)
{
    return ProcessCatalog(game, paths, false);
}

bool CharacterAPIExporter::Verify(const std::string& game, const DefinitionPaths& paths)
{
    return ProcessCatalog(game, paths, true);
}
} // namespace toy::kit
