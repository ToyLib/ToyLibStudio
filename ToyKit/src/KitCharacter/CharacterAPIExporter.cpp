#include "KitCharacter/CharacterAPIExporter.h"
#include "KitCharacter/CharacterRegistry.h"
#include "KitCharacter/CharacterFile.h"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace toy::kit {
namespace {
bool ProcessCatalog(const std::string& game, const std::filesystem::path& directory, bool verify)
{
    auto catalog = runtime::CharacterRegistry::TryCatalog(game);
    if (!catalog)
    {
        return false;
    }

    const auto process = [&](const char* name, const std::string& text) {
        const auto path = directory / name;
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
        std::filesystem::create_directories(directory);
        std::ofstream output(path, std::ios::binary);
        output << text;
        output.close();
        if (!output)
        {
            throw std::runtime_error("Cannot write API: " + path.string());
        }
    };
    const auto metadata = catalog->Metadata(game);
    // C++ API と個体別の技を区別する。Lua 補完には全キャラクターの技を含める。
    const auto characters = directory.parent_path() / "Characters";
    if (std::filesystem::is_directory(characters))
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(characters))
        {
            if (entry.path().extension() != ".json" || !entry.is_regular_file()) continue;
            runtime::CharacterRegistry local;
            local.RegisterSkills(character::ReadCharacter(entry.path()));
            catalog->actions.merge(local.actions);
        }
    }
    process("CharacterAPI.json", metadata);
    process("BehaviorAPI.lua", catalog->LuaAnnotations());
    return true;
}
} // namespace

bool CharacterAPIExporter::Export(const std::string& game, const std::filesystem::path& directory)
{
    return ProcessCatalog(game, directory, false);
}

bool CharacterAPIExporter::Verify(const std::string& game, const std::filesystem::path& directory)
{
    return ProcessCatalog(game, directory, true);
}
} // namespace toy::kit
