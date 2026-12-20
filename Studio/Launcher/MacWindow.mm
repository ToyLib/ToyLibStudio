#include "MacWindow.h"

#import <AppKit/AppKit.h>

namespace
{

// SDL が管理するウィンドウの所有権を移さず、タイトルバーの設定に必要な参照だけを取得する。
NSWindow* GetNSWindow(SDL_Window* window)
{
    return (__bridge NSWindow*)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
}

} // namespace

namespace toy::launcher
{

void ApplyMacTitleBarStyle(SDL_Window* window)
{
    NSWindow* nsWindow = GetNSWindow(window);
    if (!nsWindow)
    {
        return;
    }

    nsWindow.styleMask |= NSWindowStyleMaskFullSizeContentView;
    nsWindow.titlebarAppearsTransparent = YES;
}

float GetMacTitleBarHeight(SDL_Window* window)
{
    NSWindow* nsWindow = GetNSWindow(window);
    if (!nsWindow)
    {
        return 0.0f;
    }

    // contentLayoutRect はタイトルバーに隠れない部分
    return static_cast<float>(
        NSHeight(nsWindow.contentView.bounds) - NSHeight(nsWindow.contentLayoutRect));
}

} // namespace toy::launcher
