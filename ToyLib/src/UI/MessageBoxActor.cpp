#include "Utils/Log.h"
#include "UI/MessageBoxActor.h"

#include "Engine/Core/Application.h"
#include "Input/InputSystem.h"
#include "Asset/AssetManager.h"
#include "Asset/Font/TextFont.h"

#include "Asset/Material/Texture.h"

#include "Graphics/Sprite/TextSpriteComponent.h"
#include "UI/MessageTextComponent.h"
#include "UI/ChoiceListActor.h"
#include "Render/IRenderer.h"

#include <cmath>

namespace toy {

MessageBoxActor::MessageBoxActor(Application* app, const Desc& desc)
    : UIScreen(app)
    , mDesc(desc)
    , mEndPadding(desc.padding)
{
    SetActorID("MessageBox");

    // 背景
    mFrame.Create(this, 900, 901);
    mFrame.ApplyStyle(mDesc.frame);

    SetTransition(mDesc.transition);
    SetPausesGame(mDesc.pauseGame);

    // 本文
    mText = CreateComponent<MessageTextComponent>(9001, VisualLayer::UI);

    ApplyFont();

    // 色・行間
    mText->SetColor(mDesc.textColor);
    mText->SetSoftShadow();
    mText->SetLineGapPx(mDesc.lineGapPx);

    // 送りインジケータ（本文と同じフォント・色）
    mIndicator = CreateComponent<TextSpriteComponent>(9002, VisualLayer::UI);
    ApplyIndicatorStyle();

    // 初期レイアウト反映（位置・背景サイズ・折り返し幅）
    SetLayout(mDesc.layout);

    // 初期は非表示
    SetEnabled(false);
}

void MessageBoxActor::ApplyFont()
{
    if (!mDesc.font && !mDesc.defaultFontPath.empty())
    {
        auto* assets = GetApp()->GetAssetManager();
        const auto [mount, path] = assets->SplitPath(mDesc.defaultFontPath);
        mDesc.font = assets->GetFont(mount, path, mDesc.defaultFontSize);
    }
    mText->SetFont(mDesc.font);
}

void MessageBoxActor::ApplyDesc(const Desc& desc)
{
    mDesc = desc;
    mEndPadding = desc.padding;
    mTextOffset = Vector2::Zero;

    // 描画順とレイヤーはコンポーネント生成時に決まるため、設定の再適用では変更しない。
    mFrame.ApplyStyle(mDesc.frame);
    SetTransition(mDesc.transition);
    SetPausesGame(mDesc.pauseGame);

    if (mText)
    {
        ApplyFont();
        mText->SetColor(mDesc.textColor);
        mText->SetLineGapPx(mDesc.lineGapPx);
    }

    ApplyIndicatorStyle();
    SetLayout(mDesc.layout);
}

void MessageBoxActor::SetTextInsets(Vector2 start, Vector2 end, Vector2 offset)
{
    mDesc.padding = start;
    mEndPadding = end;
    mTextOffset = offset;
    ApplyLayout();
}

int MessageBoxActor::PreviewMessage(const std::string& text)
{
    return ShowImmediate(text);
}

int MessageBoxActor::ShowAuto(const std::string& text)
{
    if (IsVisible())
    {
        return 0;
    }
    if (text.empty())
    {
        SetEnabled(false);
        return 0;
    }
    return ShowImmediate(text);
}

int MessageBoxActor::ShowImmediate(const std::string& text)
{
    PrepareMessage(text, nullptr);
    // UI スタックを経由しないため、直前のフェードアウトを解除する。
    for (auto* visual : GetAllComponents<VisualComponent>())
    {
        visual->SetAlphaMultiplier(1.f);
    }
    mText->FinishTyping();
    return mText->GetPageCount();
}

void MessageBoxActor::SetFrameVisible(bool background, bool border)
{
    mFrame.SetPartsVisible(background, border);
}

void MessageBoxActor::SetEnabled(bool enabled)
{
    mEnabled = enabled;
    mFrame.SetVisible(enabled);
    if (mText)
    {
        mText->SetVisible(enabled);
    }
    if (mIndicator)
    {
        mIndicator->SetVisible(false);   // 表示は UpdateIndicator が決める
    }
}

void MessageBoxActor::AttachChoiceList(ChoiceListActor* list)
{
    mChoiceList = list ? list->GetHandle() : ActorHandle{};
}

void MessageBoxActor::Show(const std::string& text, std::function<void()> onClose)
{
    PrepareMessage(text, std::move(onClose));
    UIScreen::Show();
}

void MessageBoxActor::PrepareMessage(const std::string& text, std::function<void()> onClose)
{
    mOnClose = std::move(onClose);

    // 通常メッセージとして開く（前回の選択肢は捨てる）
    mChoices.clear();
    mOnDecide        = nullptr;
    mChoiceShown     = false;
    mChoiceCancelled = false;

    SetEnabled(true);

    // 直前にDescが変わってても正しく反映
    ApplyLayout();

    mText->SetMessage(text);
}

void MessageBoxActor::ShowWithChoices(const std::string& text,
                                      const std::vector<std::string>& choices,
                                      DecideFn onDecide,
                                      int initialIndex)
{
    if (!mChoiceList.Resolve())
    {
        toy::LogWarn("[MessageBox] ShowWithChoices: ChoiceList is not attached. Opened as a plain message.");
    }

    Show(text);

    if (mChoiceList.Resolve())
    {
        mChoices = choices;
        mInitialChoice = initialIndex;
        mOnDecide = std::move(onDecide);
    }
}

void MessageBoxActor::OnHide()
{
    // 外から閉じられた場合も選択肢リストを片付ける
    if (auto* list = static_cast<ChoiceListActor*>(mChoiceList.Resolve()); mChoiceShown && list)
    {
        mChoiceShown = false;
        list->Hide();
    }
    mChoices.clear();
    mOnDecide = nullptr;

    // コールバック内で Show し直すと mOnClose が差し替わるので、退避してから呼ぶ
    auto onClose = std::move(mOnClose);
    mOnClose = nullptr;
    if (onClose)
    {
        onClose();
    }
}

void MessageBoxActor::OnHidden()
{
    // 閉じるアニメーションが終わったら部品を隠す
    if (!IsOpen())
    {
        SetEnabled(false);
    }
}

void MessageBoxActor::OnUIInput(const UIInput& input)
{
    if (!IsOpen() || !mEnabled)
    {
        return;
    }

    if (input.Confirm())
    {
        if (mText->IsTyping())
        {
            mText->FinishTyping();
        }
        else if (mText->HasNextPage())
        {
            mText->NextPage();
        }
        else if (HasPendingChoices())
        {
            // キャンセル後の出し直し
            ShowChoices();
        }
        else
        {
            Hide();
        }
    }

    else if (mDesc.allowCancel && !HasPendingChoices() && input.Cancel())
    {
        Hide();
    }
}

void MessageBoxActor::OnUpdate(float dt)
{
    if (!IsOpen() || !mEnabled)
    {
        return;
    }

    // 最後のページを出し切ったら選択肢を出す
    if (HasPendingChoices() && !mChoiceShown && !mChoiceCancelled && IsOnLastPageReady())
    {
        ShowChoices();
    }

    UpdateIndicator(dt);
}

//------------------------------------------------------------------------------
// 選択肢
//------------------------------------------------------------------------------
bool MessageBoxActor::IsOnLastPageReady() const
{
    return !mText->IsTyping() && !mText->HasNextPage();
}

void MessageBoxActor::ShowChoices()
{
    auto* list = static_cast<ChoiceListActor*>(mChoiceList.Resolve());
    if (!list || mChoices.empty())
    {
        return;
    }

    // メッセージの右上に、右端をそろえて置く
    const UIRect root = GetUIRootRect(GetApp()->GetRenderer());
    const UIRect& box = GetRect();

    UILayout layout = list->GetListLayout();   // 幅などはリスト側の設定を使う
    layout.anchor = UIAnchor::TopLeft;
    layout.pivot  = UIAnchor::BottomRight;
    layout.offset = root.ToLocal(Vector2(box.Right(), box.Top() - mDesc.choiceGap));
    layout.stretch = UIStretch::None;
    list->SetListLayout(layout);

    mChoiceShown     = true;
    mChoiceCancelled = false;

    list->Show(mChoices,
                      [handle = GetHandle()](int index)
                      {
                          auto* box = static_cast<MessageBoxActor*>(handle.Resolve());
                          if (!box)
                          {
                              return;
                          }
                          // 閉じてから通知（onDecide の中で Show し直せるように）
                          auto onDecide = std::move(box->mOnDecide);
                          box->mChoiceShown = false;
                          box->Hide();
                          if (onDecide)
                          {
                              onDecide(index);
                          }
                      },
                      [handle = GetHandle()]()
                      {
                          auto* box = static_cast<MessageBoxActor*>(handle.Resolve());
                          if (!box)
                          {
                              return;
                          }
                          // キャンセル：メッセージに戻る（Confirm でもう一度出せる）
                          box->mChoiceShown     = false;
                          box->mChoiceCancelled = true;
                      }, mInitialChoice);
}

//------------------------------------------------------------------------------
// 送りインジケータ
//  - 文字送り中は隠し、ページを出し切ったら右下で上下に揺らす
//------------------------------------------------------------------------------
void MessageBoxActor::ApplyIndicatorStyle()
{
    if (!mIndicator)
    {
        return;
    }

    mIndicator->SetFont(mDesc.font);
    mIndicator->SetColor(mDesc.textColor);
    mIndicator->SetText(mDesc.indicatorText);
}

void MessageBoxActor::UpdateIndicator(float dt)
{
    if (!mIndicator)
    {
        return;
    }

    // 選択肢を出している間（最後のページ）は ▼ を出さない
    const bool waitingChoice = mChoiceShown && !mText->HasNextPage();
    const bool show = mDesc.showIndicator && !mText->IsTyping() && !waitingChoice;
    if (!show)
    {
        mIndicator->SetVisible(false);
        mIndicatorTime = 0.0f;   // 出るたびに同じ位相から揺らす
        return;
    }

    mIndicatorTime += dt;
    const float bob = std::sin(mIndicatorTime * mDesc.indicatorBobSpeed) * mDesc.indicatorBobPx;

    mIndicator->SetOffset(mIndicatorBase + Vector3(0.0f, bob, 0.0f));
    mIndicator->SetVisible(true);
}

void MessageBoxActor::OnLayoutChanged(const UIRect& rect)
{
    if (!mText)
    {
        return;
    }

    // 自動送りとプレビューは開閉アニメーションの開始位置からずらさない。
    if (mEnabled && !IsVisible())
    {
        SetPosition(Vector3(rect.pos.x, rect.pos.y, GetPosition().z));
    }

    // 背景サイズ（Actor 位置 = 矩形の左上）
    mFrame.SetRect(GetLocalRect());

    // 本文の折り返し条件
    const auto inner = GetLocalRect().Inset(mDesc.padding, mEndPadding);
    mText->SetTextBoxSize(inner.size);
    mText->SetPadding(Vector2::Zero);

    // 本文開始位置（padding分だけ内側）
    const auto origin = inner.pos + mTextOffset;
    mText->SetOffset(Vector3(origin.x, origin.y, 0.0f));

    // インジケータ：padding の内側、右下
    if (mIndicator)
    {
        Vector2 indSize = Vector2::Zero;
        if (auto tex = mIndicator->GetTexture())
        {
            indSize = Vector2(static_cast<float>(tex->GetWidth()), static_cast<float>(tex->GetHeight()));
        }
        mIndicatorBase = Vector3(rect.size.x - mEndPadding.x - indSize.x,
                                 rect.size.y - mEndPadding.y - indSize.y,
                                 0.0f);
    }
}

} // namespace toy
