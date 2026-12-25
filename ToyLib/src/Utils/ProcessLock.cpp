#include "Utils/ProcessLock.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace toy {
ProcessLock::ProcessLock(const std::filesystem::path& path, bool shared)
{
#ifdef _WIN32
    handle = CreateFileW(path.c_str(), GENERIC_READ, shared ? FILE_SHARE_READ : 0, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    locked = handle != INVALID_HANDLE_VALUE;
#else
    fd = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    locked = fd >= 0 && flock(fd, (shared ? LOCK_SH : LOCK_EX) | LOCK_NB) == 0;
#endif
}

ProcessLock::~ProcessLock()
{
#ifdef _WIN32
    if (locked) CloseHandle(handle);
#else
    if (fd >= 0) close(fd);
#endif
}
}
