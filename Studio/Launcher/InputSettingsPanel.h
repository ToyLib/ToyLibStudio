#pragma once

#include "SettingsFile.h"
#include "Input/InputPreview.h"
#include <array>
#include <vector>

namespace toy::launcher
{

enum class InputDevice { Keyboard, Gamepad };

class InputAssignments
{
public:
    bool Read(const SettingsFile& file);
    const std::vector<std::string>& Names(Button button, InputDevice device) const;
    Button Conflict(Button button, InputDevice device, const std::string& name) const;
    // 末尾の位置なら追加、空の名前なら解除。
    bool Edit(SettingsFile& file, Button button, InputDevice device, size_t index, const std::string& name);

private:
    using Row = std::array<std::vector<std::string>, 2>;
    std::array<Row, static_cast<size_t>(Button::Count)> mRows{};
};

class InputSettingsPanel
{
public:
    void Load(SettingsFile& file);
    bool ProcessEvent(const SDL_Event& event);
    void Draw(SettingsFile& file);

private:
    void DrawCell(SettingsFile& file, Button button, InputDevice device, const InputState& state);
    void DrawCapture(SettingsFile& file);
    void Edit(SettingsFile& file, Button button, InputDevice device, size_t index, const std::string& name);

    InputAssignments mAssignments;
    InputPreview mPreview;
    Button mTarget{Button::Count};
    InputDevice mDevice{};
    size_t mIndex{};
    bool mOpen{};
    bool mCancel{};
    std::string mCaptured;
};

} // namespace toy::launcher
