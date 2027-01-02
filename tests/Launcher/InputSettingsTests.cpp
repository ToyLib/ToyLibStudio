#include "TestSupport.h"
#include "Launcher/InputSettingsPanel.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <filesystem>
#include <fstream>

namespace tests
{
using namespace toy;
using namespace toy::launcher;

void RunInputSettingsTests()
{
    namespace fs = std::filesystem;
    constexpr auto kKeys = InputDevice::Keyboard;
    constexpr auto kPad = InputDevice::Gamepad;
    const auto root = fs::temp_directory_path() / ("InputSettings_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root / "ToyLib/Settings");
    const auto source = fs::path(__FILE__).parent_path().parent_path().parent_path();
    fs::copy_file(source / "ToyLib/Settings/InputConfig.json", root / "ToyLib/Settings/InputConfig.json");
    const auto previous = fs::current_path();
    fs::current_path(root);
    SettingsFile file{"InputConfig.json"};
    LoadSettingsFile(file);
    InputAssignments assignments;
    CHECK(file.loaded && !file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::LeftStickUp, kKeys).at(0) == "Up");
    CHECK(assignments.Edit(file, Button::LeftStickUp, kKeys, 0, "W"));
    CHECK(file.dirty && assignments.Conflict(Button::LeftStickUp, kKeys, "W") == Button::RightStickUp);
    CHECK(assignments.Edit(file, Button::LeftStickUp, kKeys, 1, "Escape"));
    CHECK(!assignments.Edit(file, Button::LeftStickUp, kKeys, 2, "Escape"));
    CHECK(assignments.Edit(file, Button::A, kKeys, 0, ""));
    CHECK(assignments.Edit(file, Button::B, kPad, 0, "A"));
    CHECK(assignments.Conflict(Button::B, kPad, "A") == Button::A);
    CHECK(SaveSettingsFile(file) && !file.dirty);
    LoadDefaultSettings(file);
    CHECK(file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::A, kKeys).at(0) == "Z");
    CHECK(assignments.Names(Button::L3, kKeys).at(0) == "LeftCtrl");
    CHECK(assignments.Names(Button::R3, kKeys).at(0) == "RightCtrl");
    LoadSettingsFile(file);
    CHECK(file.loaded && !file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::A, kKeys).empty());
    CHECK(assignments.Names(Button::L3, kKeys).at(0) == "LeftCtrl");
    CHECK(assignments.Names(Button::R3, kKeys).at(0) == "RightCtrl");
    CHECK(assignments.Names(Button::LeftStickUp, kKeys).at(1) == "Escape");
    CHECK(assignments.Names(Button::B, kPad).at(0) == "A");
    fs::current_path(previous);
    fs::remove_all(root);

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xF00D/0xCAFE");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    {
        InputPreview preview;
        CHECK(preview.Configure(file.data));
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_ESCAPE;
        CHECK(InputPreview::PressedKey(event) == Key::Escape);
        event.key.repeat = true;
        CHECK(InputPreview::PressedKey(event) == Key::Count);
        event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
        CHECK(InputPreview::PressedButton(event) == PadButton::South);
        CHECK(InputPreview::ParseButton("South") == InputPreview::ParseButton("A"));

        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0xF00D;
        desc.product_id = 0xCAFE;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        const auto id = SDL_AttachVirtualJoystick(&desc);
        CHECK(id);
        auto* pad = SDL_OpenJoystick(id);
        CHECK(pad);
        const auto sample = [&]() -> const InputState&
        {
            while (SDL_PollEvent(&event))
            {
                preview.ProcessEvent(event);
            }
            return preview.Sample();
        };
        CHECK(sample().Gamepad.IsConnected());
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
        CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 32767));
        const auto& state = sample();
        CHECK(state.Down(Button::A) && state.Down(Button::B) && state.LeftStick().x > .99f);
        CHECK(assignments.Edit(file, Button::B, kPad, 0, ""));
        CHECK(preview.Configure(file.data));
        CHECK(sample().Released(Button::B) && state.Down(Button::A));
        SDL_CloseJoystick(pad);
        CHECK(SDL_DetachVirtualJoystick(id));
        CHECK(!sample().Gamepad.IsConnected() && state.LeftStick().x == 0.f);

        InputSettingsPanel panel;
        panel.Load(file);
        auto* context = ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {820, 640};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        for (const auto width : {610.f, 610.f, 340.f})
        {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({width, 410});
            ImGui::Begin("Input");
            panel.Draw(file);
            ImGui::End();
            ImGui::Render();
            CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        }
        ImGui::DestroyContext(context);
    }
    SDL_Quit();
}
} // namespace tests
