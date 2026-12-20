#pragma once

#include "Engine/Core/Actor.h"
#include "UI/UILayout.h"
#include "UI/UIInput.h"
#include "Utils/Easing.h"


namespace toy {

//==============================================================
// UITransition
//  - UIScreen の開閉アニメーション設定
//  - 開く：fade/slide の「開始状態」→ 通常状態
//    閉じる：通常状態 → 「開始状態」（同じカーブを逆再生）
//  - duration が 0 以下なら補間を省き、直ちに開閉後の状態へ移る。
//==============================================================
struct UITransition
{
    float   duration  { 0.15f };
    Ease    ease      { Ease::OutCubic };
    float   fadeFrom  { 0.0f };                  // 開始時のアルファ倍率
    Vector2 slideFrom { Vector2(0.0f, 16.0f) };  // 開始時のずれ（px、+Y 下）
};

//==============================================================
// UIScreen
//------------------------------------------------------------------------------
// UIStack に積まれる UI の基底 Actor。
// （メッセージボックス / メニュー / 確認ダイアログ / HUD など）
//
// ・入力は Application の通常 Actor ループではなく UIStack 経由で届く
//   → スタックに積まれている間だけ OnInput() が呼ばれる
// ・Modal（既定 true）：自分より下の UI とゲーム側に入力を渡さない
//   → 会話中にプレイヤーが動く / 閉じた A がシーンにも届く、を防ぐ
// ・非 Modal（HUD 等）：入力を受け取りつつ、下にもそのまま流す
// ・PausesGame（既定 false）：積まれている間、ゲームの更新を止める
//
// Show で入力を受け始め、Hide で直ちに手放す。退場演出中も描画は継続する。
//
// レイアウト
// ・SetLayout() で画面（UI ルート矩形）に対する配置を指定する
//   → 解決した矩形の左上が Actor の位置になる
// ・中の部品は GetRect() を基準に、ローカル座標（SetOffset）で配置する
//   → OnLayoutChanged() を override して部品のサイズ・位置を合わせる
// ・ウィンドウサイズ変更時は Application が ApplyLayout() を呼び直す
//
enum class UIScreenState { Hidden, Opening, Visible, Closing };

// UI 要素を画面単位でまとめ、入力や表示の処理を管理する。
class UIScreen : public Actor
{
    bool UsesUIStack() const final { return true; }
    void OnViewportChanged() final { ApplyLayout(); }

public:
    explicit UIScreen(class Application* app);
    ~UIScreen() override;

    //--------------------------------------------------------------------------
    // Stack
    //--------------------------------------------------------------------------
    void Show();
    void Hide();
    UIScreenState GetScreenState() const { return mState; }
    float GetTransitionProgress() const { return mTransitionT; }
    bool IsOpen() const { return mState == UIScreenState::Opening || mState == UIScreenState::Visible; }
    bool IsVisible() const { return mState != UIScreenState::Hidden; }
    bool IsOnUIStack() const;

    //--------------------------------------------------------------------------
    // Modal
    //--------------------------------------------------------------------------
    void SetModal(bool modal) { mModal = modal; }
    bool IsModal() const { return mModal; }

    //--------------------------------------------------------------------------
    // Pause
    //--------------------------------------------------------------------------
    // true：スタックに積まれている間、ゲーム（Scene の Update と通常 Actor の更新）を止める
    // ・UIScreen 自身と SetUpdateWhilePaused(true) の Actor は動き続ける
    // ・閉じる（スタックから外れる）とすぐ再開する。閉じるアニメーション中はもう動いている
    void SetPausesGame(bool pause) { mPausesGame = pause; }
    bool PausesGame() const { return mPausesGame; }

    // 会話など、ゲーム進行を止めても雨や雲の演出を続ける画面で指定する。
    void SetKeepEnvironmentRunning(bool keep) { mKeepEnvironmentRunning = keep; }
    bool PausesEnvironment() const { return mPausesGame && !mKeepEnvironmentRunning; }

    //--------------------------------------------------------------------------
    // Focus（スタック最前面になった / でなくなった）
    //--------------------------------------------------------------------------
    bool HasFocus() const { return mHasFocus; }

    virtual void OnFocusGained() {}
    virtual void OnFocusLost() {}

    //--------------------------------------------------------------------------
    // Layout
    //--------------------------------------------------------------------------
    void SetLayout(const UILayout& layout);
    const UILayout& GetLayout() const { return mLayout; }

    // 解決済みの矩形（UI 論理座標、左上 = Actor の位置）
    const UIRect& GetRect() const { return mRect; }

    // 自分のサイズを基準にしたローカル矩形（左上が原点）
    UIRect GetLocalRect() const { return UIRect{ Vector2::Zero, mRect.size }; }

    // ルート矩形からレイアウトを解決し直す
    void ApplyLayout();

    //--------------------------------------------------------------------------
    // Transition
    //--------------------------------------------------------------------------
    void SetTransition(const UITransition& t) { mTransition = t; }
    const UITransition& GetTransition() const { return mTransition; }

    // 開閉アニメーション中か
    bool IsTransitioning() const { return mState == UIScreenState::Opening || mState == UIScreenState::Closing; }

protected:
    // レイアウトが解決されたときに呼ばれる（中の部品の配置はここで行う）
    virtual void OnLayoutChanged(const UIRect& rect) {}

    // 独自の生入力が必要な画面では Actor の OnInput を直接 override できる。
    void OnInput(const InputState& state) override;
    virtual void OnUIInput(const UIInput&) {}

    virtual void OnShow() {}
    virtual void OnShown() {}
    virtual void OnHide() {}
    virtual void OnHidden() {}

private:
    friend class UIStack;
    friend class UIScreenTransitionDriver;
    void SetFocus(bool focus);

    // スタック上の段数に応じて、全 VisualComponent の描画順を底上げする
    void ApplyStackDepth(int depth);

    void TickTransition(float dt);
    void ApplyTransitionVisual();
    void UpdateScreenPosition();

    bool mModal    { true };
    bool mPausesGame { false };
    bool mKeepEnvironmentRunning { false };
    bool mHasFocus { false };

    UILayout mLayout;
    UIRect   mRect;

    UIInput mInput;
    UITransition mTransition;
    float mTransitionT{}; // 0 = 閉じた状態 / 1 = 開いた状態
    UIScreenState mState{UIScreenState::Hidden};
    int mDepth{};
};

} // namespace toy
