#pragma once
#include "UI/UIScreen.h"
#include <cstdint>

#include <vector>

namespace toy {

//==============================================================
// UIStack
//------------------------------------------------------------------------------
// UIScreen を積み重ねて管理し、入力の配送とフォーカスを制御する。
// Application が 1 つ保持する（GetUIStack()）。
//
// 入力の流れ（Application::ProcessInput）
//   1. UIStack::ProcessInput : 最前面から順に UIScreen へ配送
//                              Modal な画面に当たったらそこで止める
//   2. 通常 Actor            : UI が入力を占有していなければ配送
//                              （Actor::SetAlwaysReceiveInput(true) は常に配送）
//   3. ゲーム側のフック      : 占有時は ProcessCapturedInput、通常は ProcessInput へ配送
//
// 一時停止（Application::UpdateFrame / GameFlow::Update）
//   IsGamePaused() の間は TimeOfDay・物理・通常 Actor・Scene の更新を止める
//   （UIScreen と Actor::SetUpdateWhilePaused(true) の Actor は更新する）
//
// ・画面の所有権は登録元に残る。UIStack は入力とフォーカスの管理に必要な参照だけを保持する。
//==============================================================
class UIStack
{
public:
    UIStack() = default;
    ~UIStack() = default;

    UIStack(const UIStack&) = delete;
    UIStack& operator=(const UIStack&) = delete;

    //--------------------------------------------------------------------------
    // Stack 操作
    //--------------------------------------------------------------------------
    void Clear();

    bool Contains(const UIScreen* screen) const;
    bool IsEmpty() const { return GetTop() == nullptr; }

    // 最前面（Dead は除く）
    UIScreen* GetTop() const;

    //--------------------------------------------------------------------------
    // Input
    //--------------------------------------------------------------------------
    // UIScreen へ入力を配送する。戻り値：このフレームの入力を UI が占有したか
    bool ProcessInput(const struct InputState& state);

    // 直近の ProcessInput で UI が入力を占有したか
    bool IsInputCaptured() const { return mInputCaptured; }

    //--------------------------------------------------------------------------
    // Pause
    //--------------------------------------------------------------------------
    // 入力を占有するかどうかとゲームを止めるかどうかは独立している。
    // 最前面以外も含め、いずれかの画面が PausesGame() を要求している間は true。
    bool IsGamePaused() const;
    // 会話中でも別の画面が環境演出を止めていれば、その停止を優先する。
    bool IsEnvironmentPaused() const;
    float EnvironmentDeltaTime(float dt) const { return IsEnvironmentPaused() ? 0.f : dt; }
    bool HasActiveModal() const;

    // 表示用の値だけをコピーし、デバッグ画面から画面の寿命に影響させない。
    struct ScreenInfo
    {
        std::string name;
        UIScreenState state;
        int depth;
        bool focused, modal, pausesGame;
        UIRect rect;
        float progress;
    };
    std::vector<ScreenInfo> Inspect() const;

private:
    friend class UIScreen;
    void Push(UIScreen* screen);
    void Remove(UIScreen* screen);

    // 破棄中の UIScreen から呼ぶ（仮想関数を呼ばない）
    void RemoveWithoutNotify(UIScreen* screen);

    void RefreshFocus();
    void ForgetClosing(UIScreen* screen);

    struct Entry
    {
        ActorHandle handle;
        uint64_t serial;
        UIScreen* Resolve() const;
    };
    void Erase(UIScreen* screen);
    std::vector<Entry> mScreens; // 末尾が最前面
    std::vector<ActorHandle> mClosing; // 描画のみ継続し、入力・停止判定からは除外
    ActorHandle mFocused;
    uint64_t mSerial{};
    bool mRefreshing{};
    bool mInputCaptured    { false };
};

} // namespace toy
