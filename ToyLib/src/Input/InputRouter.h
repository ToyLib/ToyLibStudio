#pragma once

#include "Input/InputSystem.h"
#include "Input/ToolShortcuts.h"
#include <SDL3/SDL.h>

namespace toy::detail {

// Application がイベント収集と配信の間だけ使用する。SDL 型は公開入力 API に渡さない。
class InputRouter
{
public:
    explicit InputRouter(InputSystem& input) : mInput(input) {}
    void Initialize(SDL_Window* window);
    void Shutdown();
    void BeginFrame();
    void ProcessEvent(const SDL_Event& event);
    const InputState& Update(InputCapture capture = {});
    void SetModal(bool modal) { mInput.mCapture.modal = modal; }

private:
    InputSystem& mInput;
    InputState mTools{};
};

} // namespace toy::detail
