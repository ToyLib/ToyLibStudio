#pragma once
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_error.h>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace toy::resources {
namespace fs = std::filesystem;

inline fs::path ExecutableDirectory()
{
    const char* base = SDL_GetBasePath();
    if (!base) throw std::runtime_error(SDL_GetError());
    auto path = fs::path(reinterpret_cast<const char8_t*>(base));
    if (path.filename().empty()) path = path.parent_path();
#ifdef __APPLE__
    for (auto p = path; !p.empty() && p != p.root_path(); p = p.parent_path())
        if (p.extension() == ".app") return p.parent_path();
#endif
    return path;
}

// A development build records its root beside the launcher. Tools/ itself is relocatable.
inline fs::path DevelopmentRoot(const fs::path& dir, std::span<const char* const> args, bool tool)
{
    for (size_t i = 0; i < args.size(); ++i)
    {
        std::string_view arg(args[i]);
        if (arg == "--root")
        {
            if (++i == args.size()) throw std::invalid_argument("Missing --root path");
            arg = args[i];
        }
        else if (arg.starts_with("--root=")) arg.remove_prefix(7);
        else continue;
        if (arg.empty() || arg.starts_with("--")) throw std::invalid_argument("Invalid --root path");
        return fs::path(std::u8string(arg.begin(), arg.end()));
    }
    if (tool && (dir.filename() == "Tools" || dir.filename() == "tools"))
        return dir.parent_path();
    std::ifstream input(dir / "ToyProjectRoot.txt", std::ios::binary);
    std::string root;
    if (!std::getline(input, root) || root.empty())
        throw std::runtime_error("Missing ToyProjectRoot.txt. Rebuild GameApp or specify --root.");
    return fs::path(std::u8string(root.begin(), root.end()));
}

// Establish the process-wide base before settings, project discovery and relative asset mounts.
inline void Enter(const fs::path& root)
{
    if (!fs::is_regular_file(root / "ToyLib/Settings/Application_Settings.json") ||
        !fs::is_directory(root / "Game") || !fs::is_directory(root / "ToyKit/Assets"))
        throw std::runtime_error("Invalid resource root: " + root.string());
    fs::current_path(root);
}
}
