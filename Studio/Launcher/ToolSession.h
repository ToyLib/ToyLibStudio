#pragma once
#include "Launcher/AssetLaunch.h"
#include "Utils/ProcessLock.h"
#include "Render/RenderBackendState.h"
#include <SDL3/SDL.h>
#include "GearUI/Text.h"
#include <stdexcept>
#include <vector>

namespace toy::launcher {
namespace fs = std::filesystem;

inline std::string PathArgument(const fs::path& path)
{
    auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

inline fs::path ToolLockPath(std::string_view id)
{
    // Stable across builds and IDEs. Tool IDs are validated against the factory table.
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : PathArgument(fs::canonical(fs::current_path())))
        hash = (hash ^ c) * 1099511628211ULL;
    return fs::temp_directory_path() / ("ToyLib-" + std::to_string(hash) + "-" + std::string(id) + ".lock");
}

inline void StartTool(const fs::path& file, std::string_view id,
                      RenderBackendType backend, const AssetLaunch& asset = {})
{
    if (!fs::is_regular_file(file)) throw std::runtime_error(kit::gear::Tr("Missing tool executable"));
    if (!ProcessLock(ToolLockPath(id)).Locked()) throw std::runtime_error(kit::gear::Tr("Tool already running"));
    std::vector<std::string> args{PathArgument(file), "--tool", std::string(id),
                                  "--tool-root", PathArgument(fs::canonical(fs::current_path()))};
    if (backend != RenderBackendType::Unknown)
        args.insert(args.end(), {"--tool-backend", backend == RenderBackendType::Vulkan ? "VK" : "GL"});
    if (!asset.game.empty())
        args.insert(args.end(), {"--project", PathArgument(asset.game), "--asset", PathArgument(asset.logical)});
    std::vector<const char*> argv;
    for (const auto& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    auto props = SDL_CreateProperties();
    const auto root = PathArgument(fs::current_path());
    bool ok = props && SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data()) &&
              SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#if SDL_VERSION_ATLEAST(3, 4, 0)
    ok = ok && SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, root.c_str());
#endif
    auto* child = ok ? SDL_CreateProcessWithProperties(props) : nullptr;
    const std::string error = child ? "" : SDL_GetError();
    SDL_DestroyProperties(props);
    if (!child) throw std::runtime_error(error);
    SDL_DestroyProcess(child);
}
}
