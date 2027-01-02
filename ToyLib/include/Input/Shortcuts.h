#pragma once

#include <SDL3/SDL.h>

namespace toy {

// 右Ctrl+右Shift+Q と macOS の Command+Q は初回押下だけを受け付ける。
inline bool IsQuitShortcut(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat || event.key.key != SDLK_Q)
    {
        return false;
    }

    const auto mods = event.key.mod;
    // AltGr や Alt を含む別のショートカットは終了操作にしない。
    if (mods & (SDL_KMOD_ALT | SDL_KMOD_MODE))
    {
        return false;
    }

    const auto ctrlShift = mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT);
    const bool gui = (mods & SDL_KMOD_GUI) != 0;
#if defined(__APPLE__)
    if (gui)
    {
        return ctrlShift == 0;
    }
#endif
    return !gui && ctrlShift == (SDL_KMOD_RCTRL | SDL_KMOD_RSHIFT);
}

} // namespace toy
