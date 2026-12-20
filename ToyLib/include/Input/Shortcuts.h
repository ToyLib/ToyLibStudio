#pragma once

#include <SDL3/SDL.h>

namespace toy {

// Ctrl+Shift+Q と macOS の Command+Q は初回押下だけを受け付ける。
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

    const bool ctrl = (mods & SDL_KMOD_CTRL) != 0;
    const bool shift = (mods & SDL_KMOD_SHIFT) != 0;
    const bool gui = (mods & SDL_KMOD_GUI) != 0;
#if defined(__APPLE__)
    if (gui)
    {
        return !ctrl && !shift;
    }
#endif
    return ctrl && shift && !gui;
}

} // namespace toy
