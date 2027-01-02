#pragma once
#include "Input/InputSystem.h"
#include <vector>
#include "json.hpp"

namespace toy::detail {

struct ButtonBinding
{
    std::vector<Key>      Keyboard; // キーボード
    std::vector<PadButton> Gamepad;  // パッドボタン (SDL3 Gamepad)
};

// デバイス固有の入力とゲーム内の操作ボタンを対応付ける。
class InputBindings
{
public:
    bool Load(const std::string& defaultPath, const std::string& userPath);
    bool Configure(const nlohmann::json& root);
    void Apply(InputState& state) const;
    std::string Label(Button button, const InputState& state) const;
    std::string GamepadLabel(PadButton position, const GamepadState& pad) const;
    std::string GamepadLabel(Button button, const GamepadState& pad) const;

private:
    enum class Layout { Auto, Nintendo, Xbox, Sony };
    Layout mLayout{};
    bool Down(const InputState& state, Button button) const;
    std::array<ButtonBinding, static_cast<size_t>(Button::Count)> mButtonBindings;
};

} // namespace toy::detail
