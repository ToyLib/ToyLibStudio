#pragma once
#include "Launcher/ToolSession.h"
#include "Engine/Core/ApplicationEntry.h"
#include <chrono>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace toy::launcher {
#ifdef _WIN32
inline constexpr auto SessionBinary = "GameApp.exe";
#else
inline constexpr auto SessionBinary = "GameApp";
#endif

inline fs::path RunningBinary()
{
    const auto* base = SDL_GetBasePath();
    if (!base) return {};
    const auto& exe = GetLaunchOptions().executable;
    return fs::path(reinterpret_cast<const char8_t*>(base)) /
           fs::path(std::u8string(exe.begin(), exe.end())).filename();
}

inline bool GenerationName(const std::string& name)
{
    return name.size() == 77 && name[64] == '-' &&
           name.find_first_not_of("0123456789abcdef") == 64 &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", 65)
               == std::string::npos;
}

inline std::string FirstLine(const fs::path& path)
{
    std::ifstream in(path);
    std::string value;
    std::getline(in, value);
    return value;
}

inline bool MatchesOrigin(const fs::path& dir, const fs::path& binary)
{
    std::ifstream in(dir / ".origin");
    std::string source, relative;
    return std::getline(in, source) && std::getline(in, relative) &&
           fs::path(std::u8string(source.begin(), source.end())) == binary &&
           fs::current_path() / fs::path(relative) == dir;
}

inline fs::path ResolveSession(const fs::path& binary)
{
    try
    {
        if (binary.empty() || !fs::is_regular_file(binary)) return {};
        auto ref = binary;
        ref += ".session";
        const auto relative = fs::path(FirstLine(ref));
        const auto config = relative.parent_path();
        const auto key = config.parent_path();
        if (key.parent_path() != fs::path("tools") / "Sessions" ||
            key.filename().string().size() != 64 ||
            key.filename().string().find_first_not_of("0123456789abcdef") != std::string::npos ||
            config.filename().empty() ||
            config.filename().string().find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos ||
            !GenerationName(relative.filename().string())) return {};
        const auto dir = fs::current_path() / relative;
        if (fs::canonical(dir) != dir || !MatchesOrigin(dir, binary))
            return {};
        std::ifstream manifest(dir / ".ready");
        bool executable = false;
        for (std::string line; std::getline(manifest, line); )
        {
            std::istringstream row(line);
            uintmax_t size;
            std::string name;
            if (!(row >> size) || row.get() != ' ' || !std::getline(row, name)) return {};
            const fs::path item(std::u8string(name.begin(), name.end()));
            const auto file = dir / item;
            if (item.has_root_path() || item.lexically_normal() != item || *item.begin() == ".." ||
                fs::canonical(file) != file || !fs::is_regular_file(file) || fs::file_size(file) != size)
                return {};
            if (item == SessionBinary)
            {
                if (size != fs::file_size(binary)) return {};
                executable = true;
            }
        }
        const auto file = dir / SessionBinary;
#ifndef _WIN32
        if (access(file.c_str(), X_OK) != 0) return {};
#endif
        return executable && manifest.eof() ? file : fs::path{};
    }
    catch (const fs::filesystem_error&) { return {}; }
}

// Only collect marked siblings of the current build. Give newly spawned processes
// time to acquire their shared lease, and keep the lease outside the folder on Windows.
inline void CollectSessions(const fs::path& binary)
{
    const auto file = ResolveSession(binary);
    if (file.empty()) return;
    const auto current = file.parent_path();
    std::error_code ec;
    fs::directory_iterator it(current.parent_path(), ec);
    while (!ec && it != fs::directory_iterator{})
    {
        auto dir = it->path();
        it.increment(ec);
        if (dir == current || !GenerationName(PathArgument(dir.filename()))) continue;
        std::error_code error;
        if (fs::canonical(dir, error) != dir || !MatchesOrigin(dir, binary) ||
            !fs::is_regular_file(dir / ".ready", error)) continue;
        const auto timestamp = fs::last_write_time(dir / ".ready", error);
        if (error || timestamp > fs::file_time_type::clock::now() - std::chrono::minutes(1)) continue;
        auto lease = dir;
        lease += ".lock";
        ProcessLock exclusive(lease);
        if (exclusive.Locked() && ResolveSession(binary) == file) fs::remove_all(dir, error);
    }
}
}
