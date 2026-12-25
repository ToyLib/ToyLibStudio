#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>
#include <string>

namespace toy::kit::gear {

//=============================================================================
// ImeOverlay
//  ImGui が描く確定済みの文字に加え、入力カーソルの位置に変換中の文字列を重ねる。
//  候補一覧の表示は OS に任せる。
//=============================================================================
class ImeOverlay
{
public:
    static void SetHint(); // SDL_Init の前に呼ぶ。

    // SDL バックエンド初期化後に一度だけ登録し、コンテキストと同じ期間保持する。
    void Install(SDL_Window* window);
    void ProcessEvent(const SDL_Event& event);
    void Draw() const;
    static bool Composing();

private:
    static void HandleIme(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData*);
    SDL_Window* mWindow { nullptr };
    std::string mText;
    int mStart  { -1 };
    int mLength { -1 };
    ImGuiPlatformImeData mImeData;
    decltype(ImGuiPlatformIO::Platform_SetImeDataFn) mSetImeData { nullptr };
};

} // namespace toy::kit::gear
