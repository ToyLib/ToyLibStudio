#pragma once
#include <memory>

namespace toy::kit {
// 同じユーザーの制作アプリ間で、比較から書き込み・ロールバックまでを排他する。
// 複合保存の内側では同じスレッドが保持するロックを再利用する。
class WriteLock final
{
public:
    static std::shared_ptr<WriteLock> Acquire();
    ~WriteLock();
    WriteLock(const WriteLock&) = delete;
    WriteLock& operator=(const WriteLock&) = delete;
private:
    WriteLock();
#ifdef _WIN32
    void* handle;
#else
    int fd;
#endif
};
}
