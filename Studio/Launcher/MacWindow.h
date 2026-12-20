#pragma once

#include <SDL3/SDL.h>

// macOS 専用のランチャーウィンドウの見た目の設定
namespace toy::launcher
{

// 半透明の背景をタイトルバーまで広げるため、本文をバーの下まで延ばす。
// SDL_CreateRenderer() の後に呼ぶ。
void ApplyMacTitleBarStyle(SDL_Window* window);

// 本文に重なっているタイトルバーの高さ (フルスクリーン中は 0)
float GetMacTitleBarHeight(SDL_Window* window);

} // namespace toy::launcher
