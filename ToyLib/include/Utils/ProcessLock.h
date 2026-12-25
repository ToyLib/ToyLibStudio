#pragma once
#include <filesystem>

namespace toy {
// Nonblocking OS lock. Keep the file in place so concurrent openers lock the same object.
class ProcessLock
{
public:
    explicit ProcessLock(const std::filesystem::path& path, bool shared = false);
    ~ProcessLock();
    ProcessLock(const ProcessLock&) = delete;
    ProcessLock& operator=(const ProcessLock&) = delete;
    bool Locked() const { return locked; }
private:
    bool locked{};
#ifdef _WIN32
    void* handle{};
#else
    int fd{-1};
#endif
};
}
