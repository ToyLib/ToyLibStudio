#pragma once

#include "Render/IRenderOverlay.h"
#include <SDL3/SDL_events.h>

namespace toy {

// Application が所有する任意の UI。ゲームの更新後に描画データを用意し、
// メイン画面の最終パスで IRenderOverlay::Submit を呼ぶ。
class IApplicationUI : public IRenderOverlay
{
public:
    virtual void BeforeSDLInit() {}
    virtual void Initialize() {}
    virtual void OnGameStarted() {}
    virtual bool WantsKeyboard() const { return false; }
    virtual bool WantsMouse() const { return false; }
    virtual void PrepareInput() {}
    virtual bool ProcessEvent(const SDL_Event&) { return false; }
    virtual bool HasEditorWindow() const { return false; }
    virtual bool HasAuxiliaryWindow() const { return HasEditorWindow(); }
    // true ならこのフレームの入力を通常 Actor とゲーム側フックに渡さない。
    virtual bool ProcessInput(const struct InputState&) { return false; }
    virtual void Update() {}
    virtual void Render() {}
    virtual void Shutdown() {}
};

} // namespace toy
