#pragma once
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <string>
#include <vector>

namespace toylua::workspace
{
namespace fs = std::filesystem;
inline const fs::path root = "Studio/ToyLua/Workspace";

inline fs::path pathFor(const std::string& name)
{
    return root / fs::path(std::u8string(name.begin(), name.end()));
}

inline bool ready()
{
    std::error_code ec;
    if (!fs::is_regular_file("Studio/ToyLua/Playground.cpp", ec) ||
        !fs::is_regular_file("CMakeLists.txt", ec)) return false;
    for (auto dir : {fs::path("Studio"), fs::path("Studio/ToyLua"), root})
        if (fs::is_symlink(dir, ec)) return false;
    return fs::create_directory(root, ec) || fs::is_directory(root, ec);
}

inline bool valid(const std::string& name, std::string_view ext)
{
    return name.size() > ext.size() && name.size() <= 128 && name.front() != '.' &&
        name.ends_with(ext) && name.find_first_of("/\\:*?\"<>|#") == name.npos &&
        std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; });
}

inline bool save(const std::string& name, const std::string& text, bool create = false)
{
    if (!valid(name, ".lua") || !ready()) return false;
    std::error_code ec;
    auto path = pathFor(name);
    if (fs::is_symlink(path, ec) || (create && fs::exists(path, ec))) return false;
    auto temp = path;
    temp += ".tmp";
    if (fs::is_symlink(temp, ec) || fs::exists(temp, ec)) return false;
    std::ofstream out(temp, std::ios::binary);
    out << text;
    out.close();
    if (out) fs::rename(temp, path, ec);
    if (out && !ec) return true;
    fs::remove(temp, ec);
    return false;
}

inline bool load(const std::string& name, std::string& text)
{
    if (!valid(name, ".lua") || !ready()) return false;
    std::error_code ec;
    auto path = pathFor(name);
    if (fs::is_symlink(path, ec) || !fs::is_regular_file(path, ec)) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    text.assign(std::istreambuf_iterator<char>(in), {});
    return !in.bad();
}

inline std::vector<std::string> files()
{
    std::vector<std::string> list;
    if (!ready()) return list;
    std::error_code ec;
    for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec))
    {
        auto bytes = it->path().filename().u8string();
        std::string name(bytes.begin(), bytes.end());
        if (valid(name, ".lua") && !it->is_symlink(ec) && it->is_regular_file(ec))
            list.push_back(name);
    }
    std::sort(list.begin(), list.end());
    return list;
}
}
