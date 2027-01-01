#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include <map>

namespace toy::kit {
struct ObjectDesc;
struct ParticleEffectDesc;

// サブフォルダーを含む定義一覧。複数のファイルが同じ ID を持つ場合は解決しない。
class DefinitionFiles
{
public:
    DefinitionFiles(const DefinitionPaths& paths, const char* folder);
    const std::string& Require(const std::string& id) const;
    const auto& Entries() const { return files; }
    std::filesystem::path Destination(const DefinitionPaths& paths, const std::string& id,
                                      const std::filesystem::path& opened) const;
private:
    std::string folder;
    std::map<std::string, std::string> files;
};

void ValidateReferences(const DefinitionPaths& paths, const ObjectDesc& object);
void ValidateReferences(const DefinitionPaths& paths, const ParticleEffectDesc& particle);
} // namespace toy::kit
