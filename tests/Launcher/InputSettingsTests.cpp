#include "TestSupport.h"
#include "Engine/Core/StartupSettings.h"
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
    fs::copy_file(source / "ToyLib/Settings/Application_Settings.json", root / "ToyLib/Settings/Application_Settings.json");
    SettingsFile application{"Application_Settings.json"};
    LoadSettingsFile(application);
    CHECK(application.loaded && ReadStartupSettings().sourceEditor == StartupSettings{}.sourceEditor);
    application.data["developerMode"]["sourceEditor"] = "Cursor";
    application.dirty = true;
    CHECK(SaveSettingsFile(application));
    LoadSettingsFile(application);
    CHECK(application.data.at("developerMode").at("sourceEditor") == "Cursor");
    CHECK(ReadStartupSettings().sourceEditor == "Cursor");

    SettingsFile file{"InputConfig.json"};
    LoadSettingsFile(file);
    InputAssignments assignments;
    CHECK(file.loaded && !file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::LeftStickUp, kKeys).at(0) == "Up");
    CHECK(assignments.Edit(file, Button::LeftStickUp, kKeys, 0, "W"));
    CHECK(file.dirty && assignments.Conflict(Button::LeftStickUp, kKeys, "W") == Button::RightStickUp);
    CHECK(assignments.Edit(file, Button::LeftStickUp, kKeys, 1, "Escape"));
    CHECK(!assignments.Edit(file, Button::LeftStickUp, kKeys, 2, "Escape"));
    CHECK(assignments.Edit(file, Button::South, kKeys, 0, ""));
    CHECK(assignments.Edit(file, Button::East, kPad, 0, "South"));
    CHECK(assignments.Conflict(Button::East, kPad, "South") == Button::South);
    CHECK(assignments.Names(Button::Confirm, kPad).at(0) == "East");
    CHECK(assignments.Names(Button::Cancel, kPad).at(0) == "South");
    file.data["buttonLayout"] = "Sony";
    CHECK(assignments.Edit(file, Button::Cancel, kPad, 0, "West"));
    CHECK(SaveSettingsFile(file) && !file.dirty);
    LoadDefaultSettings(file);
    CHECK(file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::South, kKeys).at(0) == "Z");
    CHECK(assignments.Names(Button::L3, kKeys).at(0) == "LeftCtrl");
    CHECK(assignments.Names(Button::R3, kKeys).at(0) == "RightCtrl");
    LoadSettingsFile(file);
    CHECK(file.loaded && !file.dirty && assignments.Read(file));
    CHECK(assignments.Names(Button::South, kKeys).empty());
    CHECK(assignments.Names(Button::L3, kKeys).at(0) == "LeftCtrl");
    CHECK(assignments.Names(Button::R3, kKeys).at(0) == "RightCtrl");
    CHECK(assignments.Names(Button::LeftStickUp, kKeys).at(1) == "Escape");
    CHECK(assignments.Names(Button::East, kPad).at(0) == "South");
    CHECK(file.data.at("buttonLayout") == "Sony");
    CHECK(assignments.Names(Button::Cancel, kPad).at(0) == "West");
    CHECK(assignments.Edit(file, Button::Cancel, kPad, 0, "South"));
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
        auto* mapping = SDL_GetGamepadMappingForID(id);
        CHECK(mapping);
        const std::string base(mapping);
        SDL_free(mapping);
        const auto layout = [&](SDL_GamepadType type, const char* mode, const char* confirm, const char* cancel)
        {
            const auto config = base + "type:" + SDL_GetGamepadStringForType(type) + ",";
            CHECK(SDL_SetGamepadMapping(id, config.c_str()));
            file.data["buttonLayout"] = mode;
            CHECK(preview.Configure(file.data));
            sample();
            CHECK(preview.GamepadLabel(InputAction::Confirm) == confirm);
            CHECK(preview.GamepadLabel(InputAction::Cancel) == cancel);
        };
        layout(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, "Auto", "A", "B");
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, true));
        CHECK(sample().Pressed(InputAction::Confirm));
        CHECK(!preview.Sample().Down(Button::South));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, false));
        CHECK(sample().Released(InputAction::Confirm));
        layout(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, "Xbox", "B", "A");
        layout(SDL_GAMEPAD_TYPE_PS5, "Auto", "○", "×");
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Nintendo", "A", "B");
        CHECK(preview.GamepadLabel(PadButton::West) == "Y");
        CHECK(preview.GamepadLabel(PadButton::North) == "X");
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Sony", "○", "×");
        CHECK(preview.GamepadLabel(PadButton::West) == "□");
        CHECK(preview.GamepadLabel(PadButton::North) == "△");
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_WEST, true));
        CHECK(sample().Pressed(Button::West));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_WEST, false));
        CHECK(sample().Released(Button::West));
        CHECK(assignments.Edit(file, Button::Confirm, kPad, 0, "North"));
        CHECK(assignments.Edit(file, Button::Cancel, kPad, 0, "West"));
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Sony", "△", "□");
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Xbox", "Y", "X");
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_NORTH, true));
        CHECK(sample().Pressed(InputAction::Confirm));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_NORTH, false));
        CHECK(sample().Released(InputAction::Confirm));
        CHECK(assignments.Edit(file, Button::Confirm, kPad, 0, ""));
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Nintendo", "", "Y");
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, true));
        CHECK(!sample().Down(InputAction::Confirm));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, false));
        CHECK(assignments.Edit(file, Button::Confirm, kPad, 0, "East"));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_WEST, true));
        CHECK(sample().Pressed(InputAction::Cancel));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_WEST, false));
        CHECK(sample().Released(InputAction::Cancel));
        CHECK(assignments.Edit(file, Button::Cancel, kPad, 0, "South"));
        layout(SDL_GAMEPAD_TYPE_XBOXONE, "Auto", "B", "A");
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
        CHECK(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 32767));
        const auto& state = sample();
        CHECK(state.Pressed(InputAction::Cancel) && !state.Down(InputAction::Confirm));
        CHECK(state.Down(Button::South) && state.Down(Button::East) && state.LeftStick().x > .99f);
        CHECK(assignments.Edit(file, Button::East, kPad, 0, ""));
        CHECK(preview.Configure(file.data));
        CHECK(sample().Released(Button::East) && state.Down(Button::South));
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
