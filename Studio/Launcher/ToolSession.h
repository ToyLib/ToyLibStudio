#pragma once
#include "Launcher/AssetLaunch.h"
#include "Utils/ProcessLock.h"
#include "Render/RenderBackendState.h"
#include <SDL3/SDL.h>
#include "GearUI/Text.h"
#include <stdexcept>
#include <vector>
#ifdef __APPLE__
#include <cerrno>
#include <crt_externs.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <memory>
#include <spawn.h>
#include <system_error>
#include <sys/wait.h>
#endif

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
#ifdef __APPLE__
    // SDL's background launch can report EINTR after the tool has already
    // started. Spawn once and reap only our child off the UI thread.
    std::vector<char*> argv;
    for (auto& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    auto pid = std::make_unique<pid_t>();
    posix_spawnattr_t attributes;
    int error = posix_spawnattr_init(&attributes);
    if (error) throw std::system_error(error, std::generic_category());
    posix_spawn_file_actions_t actions;
    error = posix_spawn_file_actions_init(&actions);
    if (!error)
    {
        error = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT);
        for (int fd = 0; !error && fd < 3; ++fd)
            error = posix_spawn_file_actions_addopen(&actions, fd, "/dev/null", fd ? O_WRONLY : O_RDONLY, 0);
        if (!error)
            error = posix_spawn(pid.get(), file.c_str(), &actions, &attributes, argv.data(), *_NSGetEnviron());
        posix_spawn_file_actions_destroy(&actions);
    }
    posix_spawnattr_destroy(&attributes);
    if (error) throw std::system_error(error, std::generic_category());

    dispatch_async_f(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), pid.release(), [](void* context) {
        std::unique_ptr<pid_t> child(static_cast<pid_t*>(context));
        while (waitpid(*child, nullptr, 0) == -1 && errno == EINTR) {}
    });
#else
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
#endif
}
}
