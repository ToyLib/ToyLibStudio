#include "TestSupport.h"
#include "../../ToyLib/src/Camera/CameraOrbitInput.h"
#include "Input/InputSystem.h"
#include "Input/ToolShortcuts.h"
#include "UI/UIInput.h"
#include "../../ToyLib/src/Input/InputRouter.h"
#include "../../ToyLib/src/Input/InputBindings.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>

namespace tests {

// デバイスから得た入力がゲーム側のボタン状態とフレーム間の変化に変換されることを検証する。
void RunInputTests()
{
    using namespace toy;
    // 接続済みの実機が先頭に選ばれても結果が変わらないようにテスト用の機器を限定する。
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xF00D/0xCAFE");
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    auto* window = SDL_CreateWindow("Input", 64, 64, SDL_WINDOW_HIDDEN);
    CHECK(window);
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = 0xF00D;
    desc.product_id = 0xCAFE;
    desc.name = "ToyLib Test Pad";
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    const auto id = SDL_AttachVirtualJoystick(&desc);
    CHECK(id);
    auto* pad = SDL_OpenJoystick(id);
    CHECK(pad);
    // SDL_PushEvent では SDL の物理キーボード状態は更新されないため、配列を直接検査する。
    detail::InputDevices devices;
    InputState keys;
    bool raw[SDL_SCANCODE_COUNT]{};
    raw[SDL_SCANCODE_SPACE] = true;
    devices.SampleKeyboard(keys, raw, {});
    CHECK(keys.Keyboard.Pressed(Key::Space));
    const auto initial = keys;
    devices.SampleKeyboard(keys, raw, {});
    CHECK(keys.Keyboard.State(Key::Space) == ButtonState::Held);
    raw[SDL_SCANCODE_SPACE] = false;
    devices.SampleKeyboard(keys, raw, {});
    CHECK(keys.Keyboard.Released(Key::Space) && initial.Keyboard.Pressed(Key::Space));
    raw[SDL_SCANCODE_ESCAPE] = true;
    devices.SampleKeyboard(keys, raw, {});
    detail::InputBindings actions;
    CHECK(actions.Configure({{"buttons", {{"Cancel", {{"keyboard", {"Escape"}}}}}}}));
    actions.Apply(keys);
    UIInput cancel;
    cancel.Read(keys);
    CHECK(cancel.Cancel());
    devices.SampleKeyboard(keys, raw, {});
    actions.Apply(keys);
    cancel.Read(keys);
    CHECK(!cancel.Cancel());
    raw[SDL_SCANCODE_ESCAPE] = false;
    raw[SDL_SCANCODE_A] = true;
    raw[SDL_SCANCODE_F7] = raw[SDL_SCANCODE_F8] = true;
    raw[SDL_SCANCODE_F3] = raw[SDL_SCANCODE_F4] = raw[SDL_SCANCODE_F9] = raw[SDL_SCANCODE_F10] = true;
    raw[SDL_SCANCODE_F11] = raw[SDL_SCANCODE_RSHIFT] = true;
    devices.SampleKeyboard(keys, raw, {.auxiliary = true, .keyboard = true});
    CHECK(!keys.Keyboard.Down(Key::A));
    CHECK(!keys.Keyboard.Down(Key::F7) && !keys.Keyboard.Down(Key::F8));
    CHECK(!keys.Keyboard.Down(Key::F11) && !keys.Keyboard.Down(Key::RightShift));
    CHECK(shortcut::PhaseMonitor.Pressed(keys) && !shortcut::Editor.Pressed(keys));
    const auto plain = InputState{}.WithKeyPressed(Key::F10);
    CHECK(shortcut::Editor.Pressed(plain) && !shortcut::PhaseMonitor.Pressed(plain));
    for (auto key : {Key::F3, Key::F4, Key::F9, Key::F10})
    {
        CHECK(keys.Keyboard.Pressed(key));
    }
    devices.SampleKeyboard(keys, raw, {});
    CHECK(!keys.Keyboard.Down(Key::A));

    InputSystem system;
    detail::InputRouter router(system);
    router.Initialize(window);
    const auto& state = system.State();
    CHECK(state.Gamepad.IsConnected());
    const auto dir = std::filesystem::temp_directory_path() / ("ToyLib-input-" + std::to_string(SDL_GetTicksNS()));
    CHECK(std::filesystem::create_directory(dir));
    const auto defaults = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()
        / "ToyLib/Settings/InputConfig.json";
    const auto user = (dir / "keys.json").string();
    detail::InputBindings bindings;
    CHECK(bindings.Load(defaults.string(), user));
    CHECK(std::filesystem::exists(user));
    CHECK(std::string(InputName(Button::South)) == "South");
    CHECK(std::string(InputName(Button::East)) == "East");
    CHECK(std::string(InputName(Button::West)) == "West");
    CHECK(std::string(InputName(Button::North)) == "North");
    std::ofstream(user) << R"({"buttonLayout":"Nintendo"})";
    CHECK(system.LoadButtonConfig(defaults.string(), user));
    CHECK(system.GamepadLabel(Button::South) == "B" && system.GamepadLabel(Button::East) == "A");
    CHECK(system.GamepadLabel(Button::West) == "Y" && system.GamepadLabel(Button::North) == "X");
    CHECK(system.GamepadLabel(InputAction::Confirm) == "A" && system.GamepadLabel(InputAction::Cancel) == "B");
    CHECK(system.ButtonLabel(Button::East) == "X");
    std::ofstream(user) << R"({"buttonLayout":"Xbox"})";
    CHECK(system.LoadButtonConfig(defaults.string(), user));
    CHECK(system.GamepadLabel(Button::South) == "A" && system.GamepadLabel(Button::East) == "B");
    CHECK(system.GamepadLabel(Button::West) == "X" && system.GamepadLabel(Button::North) == "Y");
    CHECK(system.GamepadLabel(InputAction::Confirm) == "B" && system.GamepadLabel(InputAction::Cancel) == "A");
    std::ofstream(user) << R"({"buttonLayout":"Auto"})";
    CHECK(system.LoadButtonConfig(defaults.string(), user));
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK, true));
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true));
    SDL_UpdateJoysticks();
    router.Update();
    CHECK(state.Pressed(Button::L3) && state.Pressed(Button::R3));
    CHECK(state.LeftStick().LengthSq() == 0.f && state.RightStick().LengthSq() == 0.f);
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK, false));
    CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK, false));
    SDL_UpdateJoysticks();
    router.Update();
    CHECK(state.Released(Button::L3) && state.Released(Button::R3));
    CHECK(bindings.Label(Button::L3, keys) == "LeftCtrl" && bindings.Label(Button::R3, keys) == "RightCtrl");
    InputState keyboard;
    const auto sample = [&](std::initializer_list<SDL_Scancode> codes)
    {
        bool pressed[SDL_SCANCODE_COUNT]{};
        for (auto code : codes)
        {
            pressed[code] = true;
        }
        devices.SampleKeyboard(keyboard, pressed, {});
        bindings.Apply(keyboard);
    };
    sample({SDL_SCANCODE_Z});
    CHECK(keyboard.Pressed(InputAction::Confirm) && !keyboard.UsingGamepad());
    sample({SDL_SCANCODE_X});
    CHECK(keyboard.Released(InputAction::Confirm) && keyboard.Pressed(InputAction::Cancel));
    sample({SDL_SCANCODE_LCTRL});
    CHECK(keyboard.Pressed(Button::L3) && !keyboard.Down(Button::R3));
    sample({SDL_SCANCODE_RCTRL});
    CHECK(keyboard.Released(Button::L3) && keyboard.Pressed(Button::R3));
    sample({});
    CHECK(keyboard.Released(Button::R3));
    sample({SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_W, SDL_SCANCODE_J});
    CHECK(keyboard.LeftStick().x > .7f && keyboard.LeftStick().y > .7f);
    CHECK(Math::Abs(keyboard.LeftStick().Length() - 1.f) < .0001f);
    CHECK(keyboard.RightStick().y == 1.f && keyboard.Pressed(Button::RightStickUp));
    CHECK(keyboard.Pressed(Button::DPadLeft) && !keyboard.Down(Button::DPadUp));
    CHECK(keyboard.Gamepad.LeftStick().LengthSq() == 0.f);
    sample({SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_I});
    CHECK(keyboard.LeftStick().LengthSq() == 0.f && keyboard.Released(Button::LeftStickUp));
    CHECK(!keyboard.Down(Button::LeftStickDown) && keyboard.Pressed(Button::DPadUp));
    CHECK(keyboard.RightStick().LengthSq() == 0.f);
    sample({SDL_SCANCODE_D});
    UIInput menu;
    menu.Read(keyboard);
    CHECK(menu.Right() && CameraOrbitInput::Read(keyboard).yawSpeed == Math::ToRadians(120.f));
    std::ofstream(user) << R"({"buttons":{"DPadUp":{"keyboard":["B"]}}})";
    CHECK(bindings.Load(defaults.string(), user));
    sample({SDL_SCANCODE_I});
    CHECK(!keyboard.Down(Button::DPadUp));
    sample({SDL_SCANCODE_B});
    CHECK(keyboard.Pressed(Button::DPadUp) && keyboard.LeftStick().LengthSq() == 0.f);

    const auto config = (dir / "input.json").string();
    std::ofstream(config) << R"({"buttons":{"Confirm":{"keyboard":["V"],"gamepad":["South"]},"South":{"gamepad":["South","East"]},"DPadDown":{"gamepad":["DPadDown"]}}})";
    CHECK(system.LoadButtonConfig(config, (dir / "override.json").string()));
    std::filesystem::remove_all(dir);

    router.BeginFrame();
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = SDL_GetWindowID(window);
    event.button.button = SDL_BUTTON_LEFT;
    router.ProcessEvent(event);
    router.Update();
    CHECK(state.Mouse.Pressed(MouseButton::Left));
    router.BeginFrame();
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID++;
    router.ProcessEvent(event);
    router.Update();
    CHECK(state.Mouse.State(MouseButton::Left) == ButtonState::Held);
    router.BeginFrame();
    event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    event.window.windowID = SDL_GetWindowID(window);
    router.ProcessEvent(event);
    router.Update();
    CHECK(state.Mouse.Released(MouseButton::Left));

    const auto frame = [&](int index, bool down) {
        router.BeginFrame();
        CHECK(SDL_SetJoystickVirtualButton(pad, index, down));
        SDL_UpdateJoysticks();
        router.Update();
    };
    UIInput navigation;
    frame(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
    navigation.Read(state);
    CHECK(navigation.Down() && navigation.Vertical() == 1);
    frame(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
    navigation.Read(state);
    CHECK(!navigation.Down());
    navigation.Advance(.41f);
    navigation.Read(state);
    CHECK(navigation.Down());
    frame(SDL_GAMEPAD_BUTTON_DPAD_DOWN, false);
    frame(0, true);
    CHECK(state.Gamepad.Name() == desc.name);
    CHECK(state.Pressed(Button::South));
    CHECK(state.UsingGamepad());
    CHECK(system.ButtonLabel(InputAction::Confirm) == state.Gamepad.Label(PadButton::South));
    UIInput ui;
    ui.Read(InputState::FromPressed({Button::South, Button::East}));
    CHECK(!ui.Confirm() && !ui.Cancel());
    ui.Read(state);
    CHECK(ui.Confirm() && !ui.Cancel());
    const auto captured = state;
    router.BeginFrame();
    const auto& tools = router.Update({.auxiliary = true});
    CHECK(!tools.Down(Button::South) && !tools.Gamepad.Down(PadButton::South));
    CHECK(system.Capture().keyboard && system.Capture().mouse && state.Gamepad.Down(PadButton::South));
    frame(1, true);
    CHECK(!state.Pressed(Button::South) && state.Down(Button::South));
    ui.Read(state);
    CHECK(!ui.Confirm());
    frame(0, false);
    CHECK(!state.Released(Button::South) && state.Down(Button::South));
    frame(1, false);
    CHECK(state.Released(Button::South));
    CHECK(captured.Pressed(Button::South));
    CHECK(captured.Gamepad.Down(PadButton::South));
    const auto pump = [&] {
        router.BeginFrame();
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            router.ProcessEvent(e);
        }
        router.Update();
    };
    frame(0, true);
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 32767));
    pump();
    CHECK(state.Gamepad.LeftStick().x > .99f);
    CHECK(state.Pressed(Button::LeftStickRight));
    navigation.Read(state);
    CHECK(navigation.Right());
    auto mixed = state.WithKeyPressed(Key::Up);
    bindings.Apply(mixed);
    CHECK(mixed.LeftStick().x > .99f && mixed.LeftStick().y == 0.f);
    CHECK(!mixed.Down(Button::LeftStickUp));
    frame(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
    CHECK(state.Pressed(Button::DPadDown) && state.LeftStick().y == 0.f);
    frame(SDL_GAMEPAD_BUTTON_DPAD_DOWN, false);
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 17000));
    pump();
    CHECK(state.LeftStick().x > .4f && state.LeftStick().x < .5f);
    CHECK(state.State(Button::LeftStickRight) == ButtonState::Held);
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 14000));
    pump();
    CHECK(state.Released(Button::LeftStickRight));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 17000));
    pump();
    CHECK(!state.Down(Button::LeftStickRight));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767));
    pump();
    CHECK(state.Gamepad.LeftTrigger() > .99f && state.Down(Button::L2));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX, 32767));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY, 32767));
    pump();
    const auto orbit = CameraOrbitInput::Read(state);
    CHECK(orbit.yawSpeed == state.RightStick().x * Math::ToRadians(120.f));
    CHECK(orbit.height > .7f && orbit.height < .71f);
    CHECK(state.Pressed(Button::RightStickRight) && state.Pressed(Button::RightStickDown));
    SDL_CloseJoystick(pad);
    CHECK(SDL_DetachVirtualJoystick(id));
    pump();
    CHECK(!state.Gamepad.IsConnected());
    CHECK(!state.UsingGamepad() && system.ButtonLabel(InputAction::Confirm) == "V");
    CHECK(state.Gamepad.LeftStick().x == 0);
    CHECK(CameraOrbitInput::Read(state).yawSpeed == 0.f);
    CHECK(state.Released(Button::South));
    pump();
    CHECK(!state.Released(Button::South));
    const auto second = SDL_AttachVirtualJoystick(&desc);
    CHECK(second);
    pump();
    CHECK(state.Gamepad.IsConnected());
    router.Shutdown();
    CHECK(SDL_DetachVirtualJoystick(second));
    SDL_DestroyWindow(window);
    SDL_Quit();
}

} // namespace tests
