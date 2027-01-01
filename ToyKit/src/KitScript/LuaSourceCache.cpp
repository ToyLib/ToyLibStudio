#include "KitScript/LuaSourceCache.h"
#include "../KitCore/Project/SourceFile.h"

namespace toy::kit::runtime {
std::string ReadLuaSource(const std::filesystem::path& file)
{
    if (file.extension() != ".lua")
    {
        throw std::invalid_argument("Invalid Lua path: " + file.string());
    }
    auto text = detail::ReadSourceFile(file);
    if (text.find('\0') != std::string::npos)
    {
        throw std::runtime_error("Expected a text file.");
    }
    return text;
}

std::shared_ptr<const std::string> LuaSourceCache::Read(const Path& file)
{
    const auto key = std::filesystem::absolute(file).lexically_normal();
    if (auto it = luaSources.find(key); it != luaSources.end())
    {
        return it->second;
    }
    if (auto it = failedLuaSources.find(key); it != failedLuaSources.end())
    {
        std::rethrow_exception(it->second);
    }
    try
    {
        auto source = std::make_shared<const std::string>(ReadLuaSource(file));
        luaSources.emplace(key, source);
        return source;
    }
    catch (...)
    {
        failedLuaSources.emplace(key, std::current_exception());
        throw;
    }
}

void LuaSourceCache::Clear()
{
    luaSources.clear();
    failedLuaSources.clear();
}
}
