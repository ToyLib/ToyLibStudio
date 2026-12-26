#pragma once
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace toy::kit::runtime {
std::string ReadLuaSource(const std::filesystem::path& file);

// 1 シーン分の読み込み結果を共有する。Lua VM や編集用の変更は保持しない。
class LuaSourceCache
{
    using Path = std::filesystem::path;
public:
    std::shared_ptr<const std::string> Read(const Path& file);
    void Clear();

private:
    std::map<Path, std::shared_ptr<const std::string>> luaSources;
    std::map<Path, std::exception_ptr> failedLuaSources;
};
}
