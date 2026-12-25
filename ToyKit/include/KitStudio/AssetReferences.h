#pragma once
#include "KitStudio/GearPaths.h"
#include <map>

namespace toy::kit {
struct ObjectData;
struct ParticleDefinition;

// サブフォルダーを含む定義一覧。複数のファイルが同じ ID を持つ場合は解決しない。
class DefinitionFiles
{
public:
    DefinitionFiles(const GearPaths& paths, const char* folder);
    const std::string& Require(const std::string& id) const;
    const auto& Entries() const { return files; }
    std::filesystem::path Destination(const GearPaths& paths, const std::string& id,
                                      const std::filesystem::path& opened) const;
private:
    std::string folder;
    std::map<std::string, std::string> files;
};

void ValidateReferences(const GearPaths& paths, const ObjectData& object);
void ValidateReferences(const GearPaths& paths, const ParticleDefinition& particle);
} // namespace toy::kit
