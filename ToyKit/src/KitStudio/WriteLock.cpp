#include "KitStudio/WriteLock.h"
#include <filesystem>
#include <stdexcept>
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
    : lock(std::filesystem::temp_directory_path() / "ToyLibStudio.Documents.lock")
{
    if (!lock.Locked()) throw std::runtime_error("Cannot lock documents. Retry after other saves finish.");
}
}
