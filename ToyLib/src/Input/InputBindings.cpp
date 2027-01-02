#include "InputBindings.h"
#include "Input/InputPreview.h"
#include "Utils/Log.h"
#include "Utils/JsonHelper.h"

namespace toy {

const char* InputName(MouseButton code)
{
    static constexpr const char* names[] = {"Left", "Middle", "Right", "X1", "X2"};
    static_assert(std::size(names) == static_cast<size_t>(MouseButton::Count));
    const auto index = static_cast<size_t>(code);
    return index < std::size(names) ? names[index] : "?";
}

const char* InputName(Key code)
{
    static constexpr const char* names[] = {
        "A", "B", "C", "D", "E", "F", "G", "H",
        "I", "J", "K", "L", "M", "N", "O", "P",
        "Q", "R", "S", "T", "U", "V", "W", "X",
        "Y", "Z", "Num0", "Num1", "Num2", "Num3", "Num4", "Num5",
        "Num6", "Num7", "Num8", "Num9", "F1", "F2", "F3", "F4",
        "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
        "Space", "Escape", "Enter", "Tab", "Backspace", "LeftShift", "RightShift", "LeftCtrl",
        "RightCtrl", "LeftAlt", "RightAlt", "LeftGui", "RightGui", "Up", "Down", "Left",
        "Right", "Minus", "Equals", "Comma", "Period", "Slash", "Backslash", "Semicolon",
        "Apostrophe", "LeftBracket", "RightBracket", "Grave", "Delete", "Insert", "Home", "End",
        "PageUp", "PageDown", "KeypadEnter", "Keypad0", "Keypad1", "Keypad2", "Keypad3", "Keypad4",
        "Keypad5", "Keypad6", "Keypad7", "Keypad8", "Keypad9",
    };
    static_assert(std::size(names) == static_cast<size_t>(Key::Count));
    const auto index = static_cast<size_t>(code);
    return index < std::size(names) ? names[index] : "?";
}

const char* InputName(PadButton code)
{
    static constexpr const char* names[] = {
        "South", "East", "West", "North", "Back", "Guide", "Start", "LeftStick",
        "RightStick", "LeftShoulder", "RightShoulder", "DPadUp", "DPadDown", "DPadLeft", "DPadRight", "Misc1",
        "RightPaddle1", "LeftPaddle1", "RightPaddle2", "LeftPaddle2", "Touchpad",
    };
    static_assert(std::size(names) == static_cast<size_t>(PadButton::Count));
    const auto index = static_cast<size_t>(code);
    return index < std::size(names) ? names[index] : "?";
}

const char* InputName(Button code)
{
    static constexpr const char* names[] = {
        "South", "East", "West", "North", "L1", "L2", "R1", "R2",
        "Start", "Select", "DPadUp", "DPadDown", "DPadLeft", "DPadRight",
        "LeftStickUp", "LeftStickDown", "LeftStickLeft", "LeftStickRight",
        "RightStickUp", "RightStickDown", "RightStickLeft", "RightStickRight",
        "L3", "R3", "Confirm", "Cancel",
    };
    static_assert(std::size(names) == static_cast<size_t>(Button::Count));
    const auto index = static_cast<size_t>(code);
    return index < std::size(names) ? names[index] : "?";
}

namespace detail {
namespace {
template<class Code>
Code ParseCode(const std::string& name)
{
    for (int i = 0; i < static_cast<int>(Code::Count); ++i)
    {
        if (name == InputName(static_cast<Code>(i)))
        {
            return static_cast<Code>(i);
        }
    }
    LogWarn("[InputSystem] Unknown binding: %s", name.c_str());
    return Code::Count;
}

} // namespace

// 操作設定を読み込み、デバイス別の割り当てをゲーム内のボタンに対応付ける。
bool InputBindings::Load(const std::string& defaultPath, const std::string& userPath)
{
    //---------------------------------------------------------
    // デフォルト設定を読み込み、実行環境ごとの設定ファイル(userPath)で上書き。
    // userPath が無ければデフォルト値で新規生成する。
    //---------------------------------------------------------
    nlohmann::json root;
    if (!JsonHelper::LoadWithUserOverride(defaultPath, userPath, root))
    {
        toy::LogError("[InputSystem] Failed to open button config: %s", defaultPath.c_str());
        return false;
    }

    if (!Configure(root))
    {
        toy::LogError("[InputSystem] Invalid buttons: %s", defaultPath.c_str());
        return false;
    }
    toy::Log("[InputSystem] Loaded button config: %s (override: %s)", defaultPath.c_str(), userPath.c_str());
    return true;
}

bool InputBindings::Configure(const nlohmann::json& root)
{
    if (!root.contains("buttons") || !root["buttons"].is_object())
    {
        return false;
    }

    const auto layout = root.find("buttonLayout");
    if (layout == root.end() || *layout == "Auto")
    {
        mLayout = Layout::Auto;
    }
    else if (*layout == "Nintendo")
    {
        mLayout = Layout::Nintendo;
    }
    else if (*layout == "Xbox")
    {
        mLayout = Layout::Xbox;
    }
    else if (*layout == "Sony")
    {
        mLayout = Layout::Sony;
    }
    else
    {
        return false;
    }
    const auto& buttonsObj = root["buttons"];

    // 既存のバインドをクリア
    for (auto& b : mButtonBindings)
    {
        b.Keyboard.clear();
        b.Gamepad.clear();
    }

    // "buttons": { "South": { "keyboard": [...], "gamepad": [...] }, ... }
    for (auto it = buttonsObj.begin(); it != buttonsObj.end(); ++it)
    {
        const std::string       buttonName = it.key();
        const nlohmann::json&   buttonJson = it.value();

        const auto gb = ParseCode<Button>(buttonName);
        if (gb == Button::Count)
        {
            toy::LogWarn("[InputSystem] Unknown Button in config: %s", buttonName.c_str());
            continue;
        }

        auto idx = static_cast<size_t>(gb);
        ButtonBinding& binding = mButtonBindings[idx];

        // キーボード側
        std::vector<std::string> keyNames;
        if (JsonHelper::GetStringArray(buttonJson, "keyboard", keyNames))
        {
            for (const auto& keyName : keyNames)
            {
                Key sc = ParseCode<Key>(keyName);
                if (sc != Key::Count)
                {
                    binding.Keyboard.push_back(sc);
                }
            }
        }

        // ゲームパッド側（トリガーはここでは扱わない）
        std::vector<std::string> padNames;
        if (JsonHelper::GetStringArray(buttonJson, "gamepad", padNames))
        {
            for (const auto& padName : padNames)
            {
                PadButton b = ParseCode<PadButton>(padName);
                if (b != PadButton::Count)
                {
                    binding.Gamepad.push_back(b);
                }
            }
        }
    }

    return true;
}

void InputBindings::Apply(InputState& state) const
{
    InputState::ButtonValues values{};
    for (size_t i = 0; i < values.size(); ++i)
    {
        values[i] = Down(state, static_cast<Button>(i));
    }
    state.UpdateButtons(values);
}

std::string InputBindings::GamepadLabel(PadButton position, const GamepadState& pad) const
{
    // PadButton の順序は下・右・左・上。固定配列でもゲーム操作の位置は変えない。
    constexpr std::array kNintendo{"B", "A", "Y", "X"};
    constexpr std::array kXbox{"A", "B", "X", "Y"};
    constexpr std::array kSony{"×", "○", "□", "△"};
    const auto index = static_cast<size_t>(position);
    if (index < kNintendo.size())
    {
        switch (mLayout)
        {
        case Layout::Nintendo: return kNintendo[index];
        case Layout::Xbox: return kXbox[index];
        case Layout::Sony: return kSony[index];
        default: break;
        }
    }
    return pad.Label(position);
}

std::string InputBindings::GamepadLabel(Button button, const GamepadState& pad) const
{
    const auto& buttons = mButtonBindings.at(static_cast<size_t>(button)).Gamepad;
    if (!buttons.empty())
    {
        return GamepadLabel(buttons.front(), pad);
    }
    if (button == Button::L2 || button == Button::R2)
    {
        return InputName(button);
    }
    return {};
}

std::string InputBindings::Label(Button button, const InputState& state) const
{
    const auto& keys = mButtonBindings.at(static_cast<size_t>(button)).Keyboard;
    if (state.UsingGamepad() || keys.empty())
    {
        const auto label = GamepadLabel(button, state.Gamepad);
        if (!label.empty())
        {
            return label;
        }
    }
    return keys.empty() ? std::string{} : InputName(keys.front());
}

// すべての入力元を合成してからフレーム間の変化を判定する。
bool InputBindings::Down(const InputState& state, Button button) const
{
    const auto& binding = mButtonBindings.at(static_cast<size_t>(button));
    for (auto key : binding.Keyboard)
    {
        if (state.Keyboard.Down(key))
        {
            return true;
        }
    }
    for (auto pad : binding.Gamepad)
    {
        if (state.Gamepad.Down(pad))
        {
            return true;
        }
    }
    if (button == Button::L2)
    {
        return state.Gamepad.LeftTrigger() >= .5f;
    }
    if (button == Button::R2)
    {
        return state.Gamepad.RightTrigger() >= .5f;
    }
    return false;
}

} // namespace detail
PadButton InputPreview::ParseButton(const std::string& name)
{
    return detail::ParseCode<PadButton>(name);
}

} // namespace toy
