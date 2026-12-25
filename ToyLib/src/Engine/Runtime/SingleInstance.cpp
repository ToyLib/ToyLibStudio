#include "Engine/Runtime/SingleInstance.h"
#include <iostream>

#ifdef _WIN32
    // windows.h のマクロが他へ漏れないよう、ヘッダではなくここで読み込む
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
    #include <errno.h>
    #include <cstring>
#endif

//==============================
// ロックファイル名（UNIX系）
//   - /tmp 配下にロック用ファイルを作成
//   - 同時起動チェックに使用
//==============================
#ifdef _WIN32
#ifdef TOY_PACKAGE_ID
constexpr auto MUTEX_NAME = "Local\\ToyLib-" TOY_PACKAGE_ID;
#else
constexpr auto MUTEX_NAME = "Global:ToyLib_Sample_SingleInstance_Mutex";
#endif
#else
#ifdef TOY_PACKAGE_ID
constexpr auto LOCK_FILE_NAME = "/tmp/ToyLib-" TOY_PACKAGE_ID ".lock";
#else
constexpr auto LOCK_FILE_NAME = "/tmp/my_program.lock";
#endif
#endif

namespace toy {

//======================================================================
// SingleInstance
//   - アプリの多重起動を防ぐためのユーティリティ
//   - コンストラクタでロック取得を試み、取得できなければ IsLocked() が false
//   - デストラクタでロック解放（Windows: Mutex / UNIX: lockf）
//======================================================================

SingleInstance::SingleInstance()
{
#ifdef _WIN32
    // グローバル名前空間の Mutex を作成（すでに存在する場合は多重起動）
    mMutex = CreateMutexA(NULL, FALSE, MUTEX_NAME);
    if (mMutex == NULL)
    {
        std::cerr << "CreateMutex failed: " << GetLastError() << std::endl;
        return;
    }

    DWORD err = GetLastError();
    // 名前付き Mutex は既存の場合もハンドルが返るため、作成結果から多重起動を判定する。
    if (err == ERROR_ALREADY_EXISTS)
    {
        std::cerr << "プログラムはすでに起動しています。GetLastError: "
                  << err << std::endl;
        CloseHandle(mMutex);
        mMutex = NULL;
        return;
    }
#else
    // /tmp にロック用ファイルを作成・オープン
    mFd = open(LOCK_FILE_NAME, O_CREAT | O_RDWR, 0666);
    if (mFd == -1)
    {
        // ファイル自体が開けない場合
        perror("ロックファイルを開けませんでした");
        return;
    }
    
    // lockf による排他ロックを試みる
    //   - すでにロックされていれば失敗＝他インスタンス起動中
    if (lockf(mFd, F_TLOCK, 0) == -1)
    {
        std::cerr << "プログラムはすでに起動しています: "
                  << strerror(errno) << std::endl;
        close(mFd);
        return;
    }
#endif

    // ここまで来たらロック取得成功
    mIsLocked = true;
}

SingleInstance::~SingleInstance()
{
    if (mIsLocked)
    {
#ifdef _WIN32
        // Mutex を閉じてロック解放
        if (mMutex)
        {
            CloseHandle(mMutex);
        }
#else
        // 同じ inode で次のプロセスも排他する。
        if (mFd != -1)
        {
            close(mFd);
        }
#endif
    }
}

} // namespace toy
