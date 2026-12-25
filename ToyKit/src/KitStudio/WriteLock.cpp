#include "KitStudio/WriteLock.h"
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace toy::kit {
std::shared_ptr<WriteLock> WriteLock::Acquire()
{
    static thread_local std::weak_ptr<WriteLock> current;
    if (auto held = current.lock()) return held;
    auto lock = std::shared_ptr<WriteLock>(new WriteLock);
    current = lock;
    return lock;
}

WriteLock::WriteLock()
{
    const auto dir = std::filesystem::temp_directory_path();
#ifdef _WIN32
    const auto path = dir / "ToyLibStudio.Documents.lock";
    handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (handle != INVALID_HANDLE_VALUE) return;
#else
    const auto path = dir / ("ToyLibStudio.Documents." + std::to_string(getuid()) + ".lock");
    fd = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd >= 0)
    {
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) return;
        close(fd);
    }
#endif
    throw std::runtime_error("Cannot lock documents. Retry after other saves finish.");
}

WriteLock::~WriteLock()
{
#ifdef _WIN32
    CloseHandle(handle);
#else
    close(fd);
#endif
}
}
