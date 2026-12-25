#pragma once
#include <SDL3/SDL.h>
#include "Engine/Runtime/ResourceRoot.h"
#include <filesystem>
#include <string>
#include <stdexcept>
#include <vector>

namespace toy::launcher {
inline std::filesystem::path Executable(const std::string& name, const std::filesystem::path& dir = resources::ExecutableDirectory())
{
    if (std::filesystem::exists(dir / (".gear-" + name + ".unavailable")))
        throw std::runtime_error(name + " unavailable. Build GearTools and rebuild GameApp.");
#ifdef __APPLE__
    return dir / (name + ".app") / "Contents/MacOS" / name;
#elif defined(_WIN32)
    return dir / (name + ".exe");
#else
    return dir / name;
#endif
}

inline void StartExecutable(const std::filesystem::path& file, const std::vector<std::string>& options)
{
    const auto bytes = file.u8string();
    const std::string path(bytes.begin(), bytes.end());
    if (!std::filesystem::is_regular_file(file))
        throw std::runtime_error("Missing " + path + "\nBuild GearTools and rebuild GameApp.");
    std::vector<const char*> arguments{path.c_str()};
    for (const auto& arg : options) arguments.push_back(arg.c_str());
    arguments.push_back(nullptr);
    const auto props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    auto* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) throw std::runtime_error(path + ": " + SDL_GetError());
    SDL_DestroyProcess(process);
}

inline void StartProcess(const std::string& target, const std::vector<std::string>& options)
{
    StartExecutable(Executable(target), options);
}
}
