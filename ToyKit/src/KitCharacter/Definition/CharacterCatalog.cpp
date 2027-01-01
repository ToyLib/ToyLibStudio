#include "Utils/Log.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitCharacter/Definition/CharacterCatalog.h"

namespace toy::kit::character {

namespace fs = std::filesystem;

CharacterDesc ReadCharacterAsset(const DefinitionPaths& paths, const fs::path& relativePath)
{
    auto c = ReadCharacter(paths.JsonSource(DefinitionPaths::Characters, relativePath));
    if (relativePath.stem() != c.id || !fs::is_regular_file(paths.Resolve(c.model)))
    {
        throw std::runtime_error("Invalid character ID or model");
    }
    return c;
}

CharacterCatalog ScanCharacters(const DefinitionPaths& paths,
    const std::function<void(const std::string&, const std::string&, const std::string&)>& onError)
{
    CharacterCatalog result;
    // 不正な定義はファイル単位で報告して走査を続ける。ID が重複した場合は先に登録した定義を残す。
    for (const auto& file : paths.Files(DefinitionPaths::Characters, {".json"}))
    {
        try
        {
            const fs::path path(std::u8string(file.begin(), file.end()));
            auto c = ReadCharacterAsset(paths, path);
            const auto id = c.id;
            if (!result.emplace(id, CharacterEntry{c.name, c.role, path, c.combat.has_value(), std::move(c)}).second)
            {
                toy::LogWarn("%s : duplicate character ID %s", file.c_str(), id.c_str());
            }
        }
        catch (const std::exception& e)
        {
            if (onError)
            {
                onError(fs::path(file).stem().string(), file, e.what());
            }
            toy::LogError("%s : %s", file.c_str(), e.what());
        }
    }
    return result;
}

} // namespace toy::kit::character
