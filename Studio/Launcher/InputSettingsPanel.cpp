#include "InputSettingsPanel.h"
#include "GearUI/Text.h"
#include "GearUI/Theme.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <algorithm>
#include <cfloat>

namespace toy::launcher
{
using kit::gear::Tr;
using kit::gear::Label;
namespace theme = kit::gear::theme;

namespace
{
constexpr auto kKeyboard = InputDevice::Keyboard;
constexpr auto kGamepad = InputDevice::Gamepad;

const char* FieldName(InputDevice device)
{
    return device == kKeyboard ? "keyboard" : "gamepad";
}

// 設定にある A/B/X/Y と SDL の方角名を同じボタンとして比較する。
std::string PadName(PadButton pad)
{
    switch (pad)
    {
    case PadButton::South: return "A";
    case PadButton::East: return "B";
    case PadButton::West: return "X";
    case PadButton::North: return "Y";
    default: return InputName(pad);
    }
}

struct Group
{
    const char* title{};
    std::initializer_list<Button> buttons{};
};

const Group kGroups[] = {
    {"Left stick", {Button::LeftStickUp, Button::LeftStickDown, Button::LeftStickLeft, Button::LeftStickRight, Button::L3}},
    {"Right stick", {Button::RightStickUp, Button::RightStickDown, Button::RightStickLeft, Button::RightStickRight, Button::R3}},
    {"D-pad", {Button::DPadUp, Button::DPadDown, Button::DPadLeft, Button::DPadRight}},
    {"Action buttons", {Button::A, Button::B, Button::X, Button::Y}},
    {"Shoulders and triggers", {Button::L1, Button::R1, Button::L2, Button::R2}},
    {"System buttons", {Button::Start, Button::Select}}
};

const char* Caption(Button button)
{
    switch (button)
    {
    case Button::LeftStickUp: case Button::RightStickUp: case Button::DPadUp: return Tr("↑ Up");
    case Button::LeftStickDown: case Button::RightStickDown: case Button::DPadDown: return Tr("↓ Down");
    case Button::LeftStickLeft: case Button::RightStickLeft: case Button::DPadLeft: return Tr("← Left");
    case Button::LeftStickRight: case Button::RightStickRight: case Button::DPadRight: return Tr("→ Right");
    case Button::L3: return Tr("Click (L3)");
    case Button::R3: return Tr("Click (R3)");
    default: return InputName(button);
    }
}

std::string OperationName(Button button)
{
    for (const auto& group : kGroups)
    {
        if (std::find(group.buttons.begin(), group.buttons.end(), button) != group.buttons.end())
        {
            return std::string(Tr(group.title)) + "  " + Caption(button);
        }
    }
    return InputName(button);
}

const char* FixedAxis(Button button)
{
    if (button >= Button::LeftStickUp && button <= Button::LeftStickRight)
    {
        return Tr("Left stick");
    }
    if (button >= Button::RightStickUp && button <= Button::RightStickRight)
    {
        return Tr("Right stick");
    }
    if (button == Button::L2 || button == Button::R2)
    {
        return InputName(button);
    }
    return nullptr;
}

std::string DisplayName(const std::string& name, InputDevice device)
{
    if (device == kKeyboard)
    {
        if (name == "Up")
        {
            return "↑";
        }
        if (name == "Down")
        {
            return "↓";
        }
        if (name == "Left")
        {
            return "←";
        }
        if (name == "Right")
        {
            return "→";
        }
    }
    else
    {
        if (name == "LeftStick")
        {
            return "L3";
        }
        if (name == "RightStick")
        {
            return "R3";
        }
        if (name == "LeftShoulder")
        {
            return "L1";
        }
        if (name == "RightShoulder")
        {
            return "R1";
        }
        if (name.starts_with("DPad"))
        {
            return std::string(Tr("D-pad")) + " " + DisplayName(name.substr(4), kKeyboard);
        }
    }
    return name;
}

bool IsPressed(const InputState& state, InputDevice device, const std::string& name)
{
    if (device == kGamepad)
    {
        for (int i = 0; i < static_cast<int>(PadButton::Count); ++i)
        {
            const auto button = static_cast<PadButton>(i);
            if (state.Gamepad.Down(button) && name == PadName(button))
            {
                return true;
            }
        }
        return false;
    }
    for (int i = 0; i < static_cast<int>(Key::Count); ++i)
    {
        const auto key = static_cast<Key>(i);
        if (state.Keyboard.Down(key) && name == InputName(key))
        {
            return true;
        }
    }
    return false;
}

void DrawController(const InputState& state)
{
    const float unit = std::min(ImGui::GetFontSize(), ImGui::GetContentRegionAvail().x / 14.f);
    const auto origin = ImGui::GetCursorScreenPos();
    const auto point = [&](float x, float y)
    {
        return ImVec2(origin.x + unit * x, origin.y + unit * y);
    };
    auto* draw = ImGui::GetWindowDrawList();
    const auto ink = ImGui::GetColorU32(ImGuiCol_Text);
    const auto rim = ImGui::GetColorU32(ImGuiCol_Border);
    const auto accent = ImGui::GetColorU32(theme::Accent());
    const auto fill = ImGui::GetColorU32(ImGuiCol_FrameBg);
    draw->AddRectFilled(point(.2f, .65f), point(13.8f, 5.7f), fill, 2.1f * unit);
    draw->AddRect(point(.2f, .65f), point(13.8f, 5.7f), rim, 2.1f * unit);
    const auto key = [&](Button button, float x, float y, const char* text)
    {
        const auto center = point(x, y);
        const bool down = state.Down(button);
        const float size = unit * .72f;
        const auto extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.f, text);
        const float w = std::max(.48f * unit, extent.x / 2 + unit * .17f);
        draw->AddRectFilled({center.x - w, center.y - .48f * unit}, {center.x + w, center.y + .48f * unit},
                            down ? accent : ImGui::GetColorU32(ImGuiCol_WindowBg), .4f * unit);
        draw->AddText(ImGui::GetFont(), size, {center.x - extent.x / 2, center.y - extent.y / 2},
                      down ? ImGui::GetColorU32(ImGuiCol_WindowBg) : ink, text);
    };
    key(Button::L2, 2.f, .55f, "L2");
    key(Button::L1, 3.65f, .55f, "L1");
    key(Button::R1, 10.35f, .55f, "R1");
    key(Button::R2, 12.f, .55f, "R2");
    key(Button::Select, 6.25f, 2.f, "−");
    key(Button::Start, 7.75f, 2.f, "+");
    key(Button::DPadUp, 2.3f, 2.2f, "↑");
    key(Button::DPadDown, 2.3f, 4.3f, "↓");
    key(Button::DPadLeft, 1.25f, 3.25f, "←");
    key(Button::DPadRight, 3.35f, 3.25f, "→");
    key(Button::A, 11.7f, 4.3f, "A");
    key(Button::B, 12.75f, 3.25f, "B");
    key(Button::X, 10.65f, 3.25f, "X");
    key(Button::Y, 11.7f, 2.2f, "Y");
    const auto stick = [&](float x, Vector2 axis, Button click)
    {
        draw->AddCircle(point(x, 4.f), unit * 1.22f, state.Down(click) ? accent : rim, 32, 2.f);
        draw->AddCircleFilled(point(x + .68f * axis.x, 4.f - .68f * axis.y), .52f * unit,
                              axis.LengthSq() > 0 || state.Down(click) ? accent : ink);
    };
    stick(5.55f, state.LeftStick(), Button::L3);
    stick(8.45f, state.RightStick(), Button::R3);
    ImGui::Dummy({14.f * unit, 5.85f * unit});
}
} // namespace

bool InputAssignments::Read(const SettingsFile& file)
{
    mRows = {};
    if (!file.data.contains("buttons") || !file.data["buttons"].is_object())
    {
        return false;
    }
    const auto& buttons = file.data["buttons"];
    for (size_t i = 0; i < mRows.size(); ++i)
    {
        const auto row = buttons.find(InputName(static_cast<Button>(i)));
        if (row == buttons.end())
        {
            continue;
        }
        if (!row->is_object())
        {
            return false;
        }
        for (auto device : {kKeyboard, kGamepad})
        {
            const auto field = row->find(FieldName(device));
            if (field == row->end())
            {
                continue;
            }
            if (!field->is_array())
            {
                return false;
            }
            for (const auto& entry : *field)
            {
                if (!entry.is_string())
                {
                    return false;
                }
                auto name = entry.get<std::string>();
                if (device == kGamepad)
                {
                    const auto code = InputPreview::ParseButton(name);
                    if (code != PadButton::Count)
                    {
                        name = PadName(code);
                    }
                }
                mRows[i][static_cast<size_t>(device)].push_back(name);
            }
        }
    }
    return true;
}

const std::vector<std::string>& InputAssignments::Names(Button button, InputDevice device) const
{
    return mRows.at(static_cast<size_t>(button)).at(static_cast<size_t>(device));
}

Button InputAssignments::Conflict(Button button, InputDevice device, const std::string& name) const
{
    for (size_t i = 0; i < mRows.size(); ++i)
    {
        const auto other = static_cast<Button>(i);
        const auto& names = Names(other, device);
        if (button != other && std::find(names.begin(), names.end(), name) != names.end())
        {
            return other;
        }
    }
    return Button::Count;
}

bool InputAssignments::Edit(SettingsFile& file, Button button, InputDevice device, size_t index, const std::string& name)
{
    auto& names = mRows.at(static_cast<size_t>(button)).at(static_cast<size_t>(device));
    if (index > names.size() || (!name.empty() && std::find(names.begin(), names.end(), name) != names.end()))
    {
        return false;
    }
    if (name.empty())
    {
        if (index == names.size())
        {
            return false;
        }
        names.erase(names.begin() + index);
    }
    else if (index == names.size())
    {
        names.push_back(name);
    }
    else
    {
        names[index] = name;
    }
    // 既定値の復活を防ぐため、最後の割り当ても空配列として保存する。
    file.data["buttons"][InputName(button)][FieldName(device)] = names;
    file.dirty = true;
    return true;
}

void InputSettingsPanel::Load(SettingsFile& file)
{
    if (file.loaded && (!mAssignments.Read(file) || !mPreview.Configure(file.data)))
    {
        file.loaded = false;
        file.dirty = false;
        file.error = Tr("Invalid input bindings.");
    }
}

bool InputSettingsPanel::ProcessEvent(const SDL_Event& event)
{
    mPreview.ProcessEvent(event);
    if (mTarget == Button::Count)
    {
        return false;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_QUIT ||
        event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
    {
        mCancel = true;
        return false;
    }
    const auto key = InputPreview::PressedKey(event);
    const auto pad = InputPreview::PressedButton(event);
    if (key == Key::Escape)
    {
        mCancel = true;
    }
    else if (mCaptured.empty())
    {
        if (mDevice == kKeyboard && key != Key::Count)
        {
            mCaptured = InputName(key);
        }
        if (mDevice == kGamepad && pad != PadButton::Count)
        {
            mCaptured = PadName(pad);
        }
    }
    return event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
}

void InputSettingsPanel::Edit(SettingsFile& file, Button button, InputDevice device, size_t index, const std::string& name)
{
    if (mAssignments.Edit(file, button, device, index, name))
    {
        mPreview.Configure(file.data);
    }
}

void InputSettingsPanel::DrawCell(SettingsFile& file, Button button, InputDevice device, const InputState& state)
{
    ImGui::PushID(static_cast<int>(device));
    const auto& names = mAssignments.Names(button, device);
    const auto begin = [&](size_t index)
    {
        mTarget = button;
        mDevice = device;
        mIndex = index;
        mOpen = true;
    };
    const auto* fixed = device == kGamepad ? FixedAxis(button) : nullptr;
    if (fixed)
    {
        ImGui::AlignTextToFramePadding();
        const char* direction = button == Button::L2 || button == Button::R2 ? "" : Caption(button);
        ImGui::TextDisabled("%s %s", fixed, direction);
        ImGui::SetItemTooltip("%s", Tr("Analog input is always active."));
    }
    const float width = ImGui::GetContentRegionAvail().x;
    const float size = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    for (size_t i = 0; i < names.size(); ++i)
    {
        const auto& name = names[i];
        const auto conflict = mAssignments.Conflict(button, device, name);
        const bool warning = conflict != Button::Count;
        const bool pressed = IsPressed(state, device, name);
        ImGui::PushID(static_cast<int>(i));
        const auto text = (warning ? "! " : "") + DisplayName(name, device);
        if (warning)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::Warning());
        }
        if (pressed)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::Primary());
        }
        if (ImGui::Button(text.c_str(), {std::max(size, width - 2 * (size + gap)), size}))
        {
            begin(i);
        }
        if (warning)
        {
            ImGui::SetItemTooltip("%s %s", Tr("Also assigned to"), OperationName(conflict).c_str());
        }
        else
        {
            ImGui::SetItemTooltip("%s", name.c_str());
        }
        ImGui::PopStyleColor(int(warning) + int(pressed));
        ImGui::SameLine();
        const bool remove = ImGui::Button("×", {size, size});
        ImGui::SetItemTooltip("%s", Tr("Remove"));
        ImGui::PopID();
        if (remove)
        {
            Edit(file, button, device, i, {});
            ImGui::PopID();
            return;
        }
    }
    if (names.empty() && !fixed)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", Tr("Unassigned"));
    }
    ImGui::SameLine();
    if (ImGui::Button("+", {size, size}))
    {
        begin(names.size());
    }
    ImGui::SetItemTooltip("%s", Tr("Add"));
    ImGui::PopID();
}

void InputSettingsPanel::DrawCapture(SettingsFile& file)
{
    const auto* title = Label("Assign input");
    if (mOpen)
    {
        ImGui::OpenPopup(title);
        mOpen = false;
    }
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return;
    }
    const bool keyboard = mDevice == kKeyboard;
    ImGui::TextColored(theme::Accent(), "%s  /  %s", OperationName(mTarget).c_str(), keyboard ? Tr("Keyboard") : Tr("Gamepad"));
    ImGui::TextUnformatted(keyboard ? Tr("Press a key or select one below.") : Tr("Press a gamepad button or select one below."));
    const float unit = ImGui::GetFontSize();
    if (ImGui::BeginChild("choices", {unit * 19, unit * 10}, ImGuiChildFlags_Borders))
    {
        const auto& names = mAssignments.Names(mTarget, mDevice);
        const int count = keyboard ? int(Key::Count) : int(PadButton::Count);
        for (int i = 0; i < count; ++i)
        {
            const std::string name = keyboard ? InputName(static_cast<Key>(i)) : PadName(static_cast<PadButton>(i));
            const bool assigned = std::find(names.begin(), names.end(), name) != names.end();
            ImGui::BeginDisabled(assigned);
            const auto text = DisplayName(name, mDevice);
            if (ImGui::Selectable(text.c_str(), assigned, ImGuiSelectableFlags_NoAutoClosePopups))
            {
                mCaptured = name;
            }
            ImGui::EndDisabled();
        }
    }
    ImGui::EndChild();
    if (ImGui::Button(Label("Cancel (Esc)")))
    {
        mCancel = true;
    }
    if (mCancel || !mCaptured.empty())
    {
        if (!mCancel)
        {
            Edit(file, mTarget, mDevice, mIndex, mCaptured);
        }
        mCaptured.clear();
        mCancel = false;
        mTarget = Button::Count;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void InputSettingsPanel::Draw(SettingsFile& file)
{
    const auto& state = mPreview.Sample();
    const float unit = ImGui::GetFontSize();
    if (ImGui::GetContentRegionAvail().y > 15 * unit)
    {
        DrawController(state);
        if (ImGui::GetContentRegionAvail().x > 23 * unit)
        {
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextColored(theme::Accent(), "%s", Tr("Input preview"));
            ImGui::TextDisabled("%s", state.Gamepad.IsConnected() ? state.Gamepad.Name().c_str() : Tr("Gamepad disconnected"));
            ImGui::Text("L   %+.2f   %+.2f", state.LeftStick().x, state.LeftStick().y);
            ImGui::Text("R   %+.2f   %+.2f", state.RightStick().x, state.RightStick().y);
            ImGui::EndGroup();
        }
    }
    ImGui::TextWrapped("%s", Tr("Click to change   + Add   × Remove   ! Shared"));
    if (ImGui::BeginTable("bindings", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollX, {},
        std::max(unit * 27.f, ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize)))
    {
        ImGui::TableSetupColumn(Tr("Button"), ImGuiTableColumnFlags_WidthFixed, unit * 6.5f);
        ImGui::TableSetupColumn(Tr("Keyboard"), ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupColumn(Tr("Gamepad"), ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (const auto& group : kGroups)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const bool expanded = ImGui::TreeNodeEx(Tr(group.title), ImGuiTreeNodeFlags_SpanAllColumns |
                ImGuiTreeNodeFlags_LabelSpanAllColumns | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Framed);
            if (!expanded)
            {
                continue;
            }
            for (auto button : group.buttons)
            {
                ImGui::PushID(static_cast<int>(button));
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (state.Down(button))
                {
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(theme::Primary()));
                }
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(Caption(button));
                ImGui::SetItemTooltip("%s", InputName(button));
                ImGui::TableSetColumnIndex(1);
                DrawCell(file, button, kKeyboard, state);
                ImGui::TableSetColumnIndex(2);
                DrawCell(file, button, kGamepad, state);
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    DrawCapture(file);
}

} // namespace toy::launcher
