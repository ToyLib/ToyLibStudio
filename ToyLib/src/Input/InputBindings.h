#pragma once
#include "Input/InputSystem.h"
#include <vector>
#include "json.hpp"

namespace toy::detail {

struct ButtonBinding
{
    std::string label; // 設定で最初に有効なキーとパッドの表示名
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
    const std::string& Label(Button button) const
    {
        return mButtonBindings.at(static_cast<size_t>(button)).label;
    }

private:
    bool Down(const InputState& state, Button button) const;
    std::array<ButtonBinding, static_cast<size_t>(Button::Count)> mButtonBindings;
};

} // namespace toy::detail
