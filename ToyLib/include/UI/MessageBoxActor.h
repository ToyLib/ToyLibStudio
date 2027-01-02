#pragma once

#include "UI/UIScreen.h"
#include "UI/UIFrame.h"
#include "Utils/MathUtil.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace toy {

class TextSpriteComponent;
class MessageTextComponent;
class ChoiceListActor;
class TextFont;

//==============================================================
// MessageBoxActor
//  - 背景・枠線(UIFrame) + 本文(MessageTextComponent) + 送りインジケータを束ねた UI Actor
//  - 本文や背景の初期設定は生成時に Desc でまとめて指定する。
//  - Show で UIStack に積み、Hide で外す（表示中は Modal として入力を占有）
//
// 選択肢付きメッセージ
//  - AttachChoiceList() で選択肢リストを渡しておき、ShowWithChoices() で開く
//  - 最後のページを出し切ると、メッセージの右上に選択肢を出す
//    （選択中もメッセージは表示したまま。入力は選択肢リストが受け取る）
//  - 決定するとメッセージを閉じてから onDecide(index) を呼ぶ
//  - 選択肢リストをキャンセルしたら、A でもう一度出せる
//==============================================================
class MessageBoxActor : public UIScreen
{
public:
    // 初期設定束
    struct Desc
    {
        // ----------------------------
        // レイアウト（既定：画面下中央、下端から 40px 上）
        // ----------------------------
        UILayout layout{DefaultLayout()};
        Vector2  padding{Vector2(16.0f, 16.0f)};
        
        // ----------------------------
        // 見た目
        // ----------------------------
        UIFrameStyle frame{DefaultFrame()};   // 背景 + 枠線（角丸）
        UITransition transition;                 // 開閉アニメーション（下から浮き上がる）
        
        Vector3 textColor{Vector3(1.0f, 1.0f, 1.0f)};
        int     lineGapPx{2};
        
        
        // ----------------------------
        // 送りインジケータ（文字送りが終わったら右下に表示）
        // ----------------------------
        bool        showIndicator{true};
        std::string indicatorText{"▼"};
        float       indicatorBobPx{3.0f};   // 上下に揺れる幅
        float       indicatorBobSpeed{6.0f};   // 揺れの速さ（rad/sec）
        
        // ----------------------------
        // font を優先し、未指定なら呼び出し側が指定した論理パスを使う。
        std::shared_ptr<TextFont> font;
        std::string defaultFontPath{};
        int defaultFontSize{20};
        
        // ----------------------------
        // 入力（必要なら無効化できるように）
        // ----------------------------
        bool enableBToClose{true};   // 選択肢付きのときは無効（選ばずに閉じられないように）
        bool pauseGame{};  // 開いている間ゲームを止める

        // ----------------------------
        // 選択肢付きメッセージ
        // ----------------------------
        float choiceGap{8.0f};   // メッセージと選択肢リストの間隔（px）

        static UIFrameStyle DefaultFrame()
        {
            UIFrameStyle f;
            f.bgAlpha = 0.5f;
            return f;
        }

        static UILayout DefaultLayout()
        {
            UILayout l;
            l.anchor = UIAnchor::Bottom;
            l.offset = Vector2(0.0f, -40.0f);
            l.size   = Vector2(640.0f, 160.0f);
            return l;
        }
    };
    
public:
    explicit MessageBoxActor(class Application* app, const Desc& desc);
    ~MessageBoxActor() override = default;
    
    void OnUpdate(float dt) override;
    
    using DecideFn = std::function<void(int index)>;

    void Show(const std::string& text, std::function<void()> onClose = nullptr);

    // 自動送り用。先頭ページを即時表示し、空文字で消す。通常会話中は変更しない。
    // 入力とゲーム進行には触れず、ページ数を返す。消去時・会話中は 0。
    int ShowAuto(const std::string& text);

    // 選択肢付き（事前に AttachChoiceList が必要）
    void ShowWithChoices(const std::string& text,
                         const std::vector<std::string>& choices,
                         DecideFn onDecide,
                         int initialIndex = 0);

    // 選択肢に使うリスト（寿命は呼び出し側＝Scene が管理する）
    void AttachChoiceList(ChoiceListActor* list);
    
    
    void SetFrameVisible(bool visible) { SetFrameVisible(visible, visible); }
    void SetFrameVisible(bool background, bool border);
    void SetTextInsets(Vector2 start, Vector2 end, Vector2 offset);
    // Designer 専用。プレビュー用 Actor に先頭ページを表示し、ページ数を返す。
    int PreviewMessage(const std::string& text);
    void SetEnabled(bool enabled);
    bool IsEnabled() const { return mEnabled; }
    
    // 実行中に差し替えたい場合用（任意）
    void ApplyDesc(const Desc& desc);
    
protected:
    void OnLayoutChanged(const UIRect& rect) override;
    void OnHide() override;
    void OnUIInput(const UIInput& input) override;
    void OnHidden() override;
    
private:
    void PrepareMessage(const std::string& text, std::function<void()> onClose);
    int ShowImmediate(const std::string& text);
    void ApplyFont();
    void ApplyIndicatorStyle();
    void UpdateIndicator(float dt);

    bool HasPendingChoices() const { return !mChoices.empty() && mChoiceList.Resolve(); }
    bool IsOnLastPageReady() const;
    void ShowChoices();
    
private:
    Desc mDesc;
    Vector2 mEndPadding, mTextOffset{};
    
    UIFrame               mFrame;
    MessageTextComponent* mText{};
    TextSpriteComponent*  mIndicator{};
    
    // インジケータの基準位置（ローカル）と揺れの経過時間
    Vector3 mIndicatorBase{};
    float   mIndicatorTime{};
    
    bool mEnabled{};

    std::function<void()> mOnClose;

    // 選択肢付きメッセージ
    ActorHandle mChoiceList;
    std::vector<std::string> mChoices;
    int mInitialChoice{};
    DecideFn                 mOnDecide;
    bool mChoiceShown{};   // 選択肢リストを表示中
    bool mChoiceCancelled{};   // キャンセルされた（A で出し直すまで自動で出さない）
};

} // namespace toy
