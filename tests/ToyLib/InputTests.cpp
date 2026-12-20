#include "TestSupport.h"
#include "../../ToyLib/src/Camera/CameraOrbitInput.h"
#include "Input/InputSystem.h"
#include "UI/UIInput.h"
#include "../../ToyLib/src/Input/InputRouter.h"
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
    UIInput cancel;
    cancel.Read(keys);
    CHECK(cancel.Cancel());
    devices.SampleKeyboard(keys, raw, {});
    cancel.Read(keys);
    CHECK(!cancel.Cancel());
    raw[SDL_SCANCODE_ESCAPE] = false;
    raw[SDL_SCANCODE_A] = true;
    raw[SDL_SCANCODE_F7] = raw[SDL_SCANCODE_F8] = true;
    raw[SDL_SCANCODE_F3] = raw[SDL_SCANCODE_F4] = raw[SDL_SCANCODE_F9] = raw[SDL_SCANCODE_F10] = true;
    devices.SampleKeyboard(keys, raw, {.auxiliary = true, .keyboard = true});
    CHECK(!keys.Keyboard.Down(Key::A));
    CHECK(!keys.Keyboard.Down(Key::F7) && !keys.Keyboard.Down(Key::F8));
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
    const auto config = (dir / "input.json").string();
    std::ofstream(config) << R"({"buttons":{"A":{"gamepad":["A","B"]},"DPadDown":{"gamepad":["DPadDown"]}}})";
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
    CHECK(state.Pressed(Button::A));
    UIInput ui;
    ui.Read(state);
    CHECK(ui.Confirm() && !ui.Cancel());
    const auto captured = state;
    router.BeginFrame();
    const auto& tools = router.Update({.auxiliary = true});
    CHECK(!tools.Down(Button::A) && !tools.Gamepad.Down(PadButton::South));
    CHECK(system.Capture().keyboard && system.Capture().mouse && state.Gamepad.Down(PadButton::South));
    frame(1, true);
    CHECK(!state.Pressed(Button::A) && state.Down(Button::A));
    ui.Read(state);
    CHECK(!ui.Confirm());
    frame(0, false);
    CHECK(!state.Released(Button::A) && state.Down(Button::A));
    frame(1, false);
    CHECK(state.Released(Button::A));
    CHECK(captured.Pressed(Button::A));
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
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767));
    pump();
    CHECK(state.Gamepad.LeftTrigger() > .99f && state.Down(Button::L2));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX, 32767));
    CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY, 32767));
    pump();
    const auto orbit = CameraOrbitInput::Read(state);
    CHECK(orbit.yawSpeed == Math::ToRadians(120.f) && orbit.height == 1.f);
    SDL_CloseJoystick(pad);
    CHECK(SDL_DetachVirtualJoystick(id));
    pump();
    CHECK(!state.Gamepad.IsConnected());
    CHECK(state.Gamepad.LeftStick().x == 0);
    CHECK(CameraOrbitInput::Read(state).yawSpeed == 0.f);
    CHECK(state.Released(Button::A));
    pump();
    CHECK(!state.Released(Button::A));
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
