#pragma once

#include "Input/InputSystem.h"
#include "json.hpp"

union SDL_Event;

namespace toy
{

// 設定画面用。ゲームの入力状態や保存ファイルを変更せずに割り当てを試す。
class InputPreview
{
public:
    InputPreview();
    ~InputPreview();
    bool Configure(const nlohmann::json& config);
    void ProcessEvent(const SDL_Event& event);
    const InputState& Sample();
    std::string GamepadLabel(PadButton position) const;
    std::string GamepadLabel(InputAction action) const;
    static Key PressedKey(const SDL_Event& event);
    static PadButton PressedButton(const SDL_Event& event);
    static PadButton ParseButton(const std::string& name);

private:
    InputState mState{};
    std::unique_ptr<detail::InputDevices> mDevices;
    std::unique_ptr<detail::InputBindings> mBindings;
};

} // namespace toy
