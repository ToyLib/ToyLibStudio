#pragma once

#include "KitCore/Project/DefinitionPaths.h"
#include <map>
#include <string>

namespace toy::kit {

// 既定名と異なる論理フォルダーの割り当て。
class DirectorySettings
{
public:
    std::string Value(const char* folder) const;
    void Set(const char* folder, const std::string& value);
    void Reset() { overrides.clear(); }
    bool operator==(const DirectorySettings&) const = default;

    // マウント前に相対パスと経路上のシンボリックリンクなどを検証する。
    AssetManager::Directories Directories(const std::filesystem::path& root) const;

private:
    std::map<std::string, std::string> overrides;
};

} // namespace toy::kit
