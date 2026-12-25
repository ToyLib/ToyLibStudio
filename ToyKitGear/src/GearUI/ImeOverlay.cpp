#include "GearUI/ImeOverlay.h"

namespace toy::kit::gear {
namespace {

// UTF-8 の継続バイトを飛ばし、指定文字数に対応するバイト位置を終端までの範囲で返す。
const char* AdvanceChars(const char* text, const char* end, int count)
{
    while (text < end && count > 0)
    {
        ++text;
        while (text < end && (static_cast<unsigned char>(*text) & 0xC0) == 0x80)
        {
            ++text;
        }
        --count;
    }
    return text;
}

} // namespace

void ImeOverlay::SetHint()
{
    // OSの変換ウィンドウと二重に出さない
    SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
}

void ImeOverlay::Install(SDL_Window* window)
{
    mWindow = window;
    auto& platform = ImGui::GetPlatformIO();
    mSetImeData = platform.Platform_SetImeDataFn;
    platform.Platform_ImeUserData = this;
    platform.Platform_SetImeDataFn = HandleIme;
}

bool ImeOverlay::Composing()
{
    const auto& platform = ImGui::GetPlatformIO();
    return platform.Platform_SetImeDataFn == HandleIme && platform.Platform_ImeUserData &&
        !static_cast<ImeOverlay*>(platform.Platform_ImeUserData)->mText.empty();
}

void ImeOverlay::HandleIme(ImGuiContext* context, ImGuiViewport* viewport, ImGuiPlatformImeData* data)
{
    auto& self = *static_cast<ImeOverlay*>(ImGui::GetPlatformIO().Platform_ImeUserData);
    self.mImeData = *data;
    if (!data->WantVisible)
    {
        self.mText.clear();
    }
    if (!self.mSetImeData)
    {
        return;
    }

    // 描画には ImGui 座標を使い、OS の候補ウィンドウには SDL ウィンドウ座標を渡す。
    auto native = *data;
    const auto size = ImGui::GetIO().DisplaySize;
    int w, h;
    if (data->WantVisible && size.x > 0 && size.y > 0 && SDL_GetWindowSize(self.mWindow, &w, &h))
    {
        native.InputPos.x *= w / size.x;
        native.InputPos.y *= h / size.y;
        native.InputLineHeight *= h / size.y;
    }
    self.mSetImeData(context, viewport, &native);
}

void ImeOverlay::ProcessEvent(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_TEXT_EDITING)
    {
        if (event.edit.windowID != SDL_GetWindowID(mWindow))
        {
            return;
        }
        mText = event.edit.text ? event.edit.text : "";
        mStart = event.edit.start;
        mLength = event.edit.length;
    }
    else if ((event.type == SDL_EVENT_TEXT_INPUT && event.text.windowID == SDL_GetWindowID(mWindow)) ||
             (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID == SDL_GetWindowID(mWindow)))
    {
        mText.clear();
    }
}

void ImeOverlay::Draw() const
{
    if (mText.empty() || !mImeData.WantVisible)
    {
        return;
    }

    ImDrawList* drawList = ImGui::GetForegroundDrawList();

    const char* begin = mText.c_str();
    const char* end = begin + mText.size();

    const float x = mImeData.InputPos.x + 1.0f;
    const float y = mImeData.InputPos.y;
    const float height = mImeData.InputLineHeight;
    auto* font = ImGui::GetFont();
    auto measure = [&](const char* first, const char* last) {
        return font->CalcTextSizeA(height, FLT_MAX, 0, first, last).x;
    };
    const float width = measure(begin,end);

    ImVec4 background = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
    background.w = 1.0f;
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);

    drawList->AddRectFilled(
        ImVec2(x, y), ImVec2(x + width, y + height),
        ImGui::GetColorU32(background));
    drawList->AddText(font, height, ImVec2(x, y), textColor, begin, end);

    // 下線 (選択中の文節は太線)
    const float underlineY = y + height - 1.0f;
    drawList->AddLine(
        ImVec2(x, underlineY), ImVec2(x + width, underlineY), textColor);

    if (mStart < 0)
    {
        return;
    }

    const char* selBegin = AdvanceChars(begin, end, mStart);
    const float selX = x + measure(begin,selBegin);

    if (mLength > 0)
    {
        const char* selEnd =
            AdvanceChars(selBegin, end, mLength);
        const float selWidth = measure(selBegin,selEnd);

        drawList->AddLine(
            ImVec2(selX, underlineY), ImVec2(selX + selWidth, underlineY),
            textColor, 3.0f);
    }
    else
    {
        // 変換中のカーソル
        drawList->AddLine(
            ImVec2(selX, y), ImVec2(selX, y + height), textColor);
    }
}

} // namespace toy::kit::gear
