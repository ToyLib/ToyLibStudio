#include "UI/UIScreen.h"
#include <algorithm>
#include "UI/UIStack.h"

#include "Engine/Core/Application.h"
#include "Engine/Core/Component.h"
#include "Graphics/VisualComponent.h"
#include "Render/IRenderer.h"

namespace toy {

//==============================================================
// UIScreenTransitionDriver
//  - UIScreen の開閉アニメーションを毎フレーム進める内部コンポーネント
//  - 派生クラスが OnUpdate で基底を呼ばなくても動くようにするため
//==============================================================
class UIScreenTransitionDriver : public Component
{
public:
    explicit UIScreenTransitionDriver(Actor* owner)
        : Component(owner, 0)
    {
    }

    void OnUpdate(float dt) override
    {
        static_cast<UIScreen*>(GetOwner())->TickTransition(dt);
    }
};

UIScreen::UIScreen(Application* app)
    : Actor(app)
{
    SetActorID("UIScreen");
    CreateComponent<UIScreenTransitionDriver>();
}

UIScreen::~UIScreen()
{
    // 破棄中の派生クラスにフォーカス変更を通知しないよう、スタックから参照だけを外す。
    if (auto* stack = GetApp()->GetUIStack())
    {
        stack->RemoveWithoutNotify(this);
    }
}

bool UIScreen::IsOnUIStack() const
{
    return GetApp()->GetUIStack()->Contains(this);
}

void UIScreen::SetLayout(const UILayout& layout)
{
    mLayout = layout;
    ApplyLayout();
}

void UIScreen::ApplyLayout()
{
    const UIRect root = GetUIRootRect(GetApp()->GetRenderer());
    mRect = mLayout.Resolve(root);

    UpdateScreenPosition();
    OnLayoutChanged(mRect);
}

//=============================================================================
// Transition
//=============================================================================

void UIScreen::Show()
{
    if (GetState() == State::Dead)
    {
        return;
    }
    if (!IsOpen())
    {
        mState = UIScreenState::Opening;
        OnShow();
    }
    if (!IsOpen() || GetState() == State::Dead)
    {
        return;
    }
    GetApp()->GetUIStack()->Push(this);
    if (!IsOpen() || GetState() == State::Dead)
    {
        return;
    }
    // 再表示で増えた項目にも現在の深度と透明度を反映する。
    ApplyStackDepth(mDepth);
    if (IsTransitioning())
    {
        TickTransition(0);
    }
    else
    {
        ApplyTransitionVisual();
    }
}

void UIScreen::Hide()
{
    if (!IsOpen())
    {
        return;
    }
    mState = UIScreenState::Closing;
    GetApp()->GetUIStack()->Remove(this);
    if (mState != UIScreenState::Closing)
    {
        return;
    }
    OnHide();
    if (mState == UIScreenState::Closing)
    {
        TickTransition(0);
    }
}

void UIScreen::TickTransition(float dt)
{
    mInput.Advance(dt);
    if (!IsTransitioning())
    {
        return;
    }
    const bool opening = mState == UIScreenState::Opening;
    const float step = mTransition.duration > 0 ? std::max(0.f, dt) / mTransition.duration : 1.f;
    mTransitionT = std::clamp(mTransitionT + (opening ? step : -step), 0.f, 1.f);
    ApplyTransitionVisual();
    if (opening && mTransitionT == 1.f)
    {
        mState = UIScreenState::Visible;
        OnShown();
    }
    else if (!opening && mTransitionT == 0.f)
    {
        mState = UIScreenState::Hidden;
        GetApp()->GetUIStack()->ForgetClosing(this);
        ApplyStackDepth(0);
        OnHidden();
    }
}

void UIScreen::ApplyTransitionVisual()
{
    // OutBack などは 1 を超えるので、アルファだけ 0..1 に収める
    const float e = ApplyEase(mTransition.ease, mTransitionT);
    const float alpha = Math::Clamp(mTransition.fadeFrom + (1.0f - mTransition.fadeFrom) * e, 0.0f, 1.0f);

    // 派生が後から作った部品（項目テキスト等）にも効くよう、毎回まとめて設定する
    for (auto* vc : GetAllComponents<VisualComponent>())
    {
        vc->SetAlphaMultiplier(alpha);
    }

    UpdateScreenPosition();
}

void UIScreen::UpdateScreenPosition()
{
    const float e = ApplyEase(mTransition.ease, mTransitionT);
    const Vector2 slide = mTransition.slideFrom * (1.0f - e);

    // z（描画の前後）は Actor 側の値を維持する
    SetPosition(Vector3(mRect.pos.x + slide.x, mRect.pos.y + slide.y, GetPosition().z));
}

void UIScreen::ApplyStackDepth(int depth)
{
    // 1 段あたりの底上げ量。部品の描画順（~10000）より十分大きくとる
    // 元の描画順は各部品が保持する。取り外された部品のアドレスは記録しない。
    constexpr int kDepthStep = 100000;
    mDepth = depth;
    for (auto* visual : GetAllComponents<VisualComponent>())
    {
        visual->mOrderOffset = depth * kDepthStep;
    }
}

void UIScreen::OnInput(const InputState& state)
{
    if (!HasFocus() || !IsOpen())
    {
        return;
    }
    mInput.Read(state);
    OnUIInput(mInput);
}

void UIScreen::SetFocus(bool focus)
{
    if (mHasFocus == focus)
    {
        return;
    }

    mHasFocus = focus;
    mInput = {};
    if (focus)
    {
        OnFocusGained();
    }
    else
    {
        OnFocusLost();
    }
}

} // namespace toy
