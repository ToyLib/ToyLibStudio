#include "../../ToyKitGear/src/GearEditor/Common/SceneFileBar.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include "TestSupport.h"
#include "../../ToyKitGear/src/GearEditor/AudioPanel.h"
#include "KitCore/Flow/GameFlow.h"
#include "GearEditor/SceneViewer.h"
#include "GearDebug/DebugMonitor.h"

namespace tests {
using namespace toy::kit;

static void CheckSceneFileBar()
{
    using Bar = gear::SceneFileBar;
    auto* previous = ImGui::GetCurrentContext();
    const auto language = gear::GetLanguage();
    gear::SetLanguage(gear::Language::English);
    for (bool reload : {false, true})
    {
        auto* context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {900, 600};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        ImVec2 target{};
        auto frame = [&](float width, bool dirty, bool down, bool scroll) {
            io.AddMousePosEvent(target.x, target.y);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0,0});
            ImGui::SetNextWindowSize({width,360});
            ImGui::Begin("Scene Editor", nullptr, ImGuiWindowFlags_NoDecoration);
            const auto origin = ImGui::GetCursorScreenPos();
            const auto action = Bar{dirty, true, true}.Draw();
            const auto last = ImGui::GetItemRectMin();
            CHECK((width < 400) == (last.y > origin.y));
            if (width < 400)
                target = {reload ? origin.x + 10 : last.x + 10, last.y + 8};
            Bar::Status("Definitions/Scenes/Field/Audio.json", dirty, "");
            ImGui::BeginChild("Editor");
            if (scroll) ImGui::SetScrollY(150);
            ImGui::Dummy({50, 1000});
            const float offset = ImGui::GetScrollY();
            ImGui::EndChild();
            CHECK(ImGui::GetScrollY() == 0);
            ImGui::End();
            ImGui::Render();
            return std::pair{action, offset};
        };
        frame(800, true, false, false);
        frame(310, true, false, true);
        const auto position = target;
        CHECK(frame(310, true, false, false).second > 0);
        CHECK(position.x == target.x && position.y == target.y);
        frame(310, true, true, false);
        CHECK(frame(310, true, false, false).first == Bar::Action::None);
        CHECK(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
        ImGui::DestroyContext(context);
        ImGui::SetCurrentContext(previous);
    }
    gear::SetLanguage(language);
}

void RunSceneEditorTests()
{
    CheckSceneFileBar();
    struct Room : IScene
    {
        int* visits;
        explicit Room(int* count) : visits(count) {}
        void SpawnCharacters() override { ++*visits; }
        using IScene::EmitSignal;
        bool Go(const std::string& id) { return RequestChange(id); }
    };
    int visits = 0;
    Room* room = nullptr;
    toy::Application app;
    GameFlow flow(&app);
    CHECK(flow.RegisterScene("Room", [&] {
        auto next = std::make_unique<Room>(&visits);
        room = next.get();
        return next;
    }));
    CHECK(flow.RegisterScene<IScene>("Lobby"));
    CHECK(!flow.RegisterScene<IScene>("Room"));
    CHECK(!flow.RegisterScene<IScene>(""));
    CHECK(!flow.SetInitialScene("Unknown"));
    FlowDefinition definition;
    definition.initial = "Room";
    flow.GetEventRegistry().Register({"Test.Exit"});
    definition.scenes["Room"].routes.push_back({{"Test.Exit"}, "Lobby"});
    definition.scenes["Lobby"] = {};
    const auto studio = std::filesystem::temp_directory_path() / ("SceneTools_" + std::to_string(SDL_GetTicksNS()));
    std::filesystem::create_directory(studio);
    app.GetAssetManager()->Mount(toy::Mount::Definitions, studio);
    CHECK(flow.StartFlow(definition) && visits == 1 && room->CanReloadScene());
    flow.Update(2);
    gear::AudioPanel audio(*room);
    CHECK(!audio.Dirty());
    audio.Draft().mode = BGMMode::Play;
    CHECK(audio.Dirty() && !audio.Draft().Valid());
    CHECK(room->GetAudio().Settings().mode == BGMMode::Continue);
    audio.Revert(app);
    CHECK(!audio.Dirty() && audio.Draft() == room->GetAudio().Settings());
    auto press = [&](SDL_Scancode key) {
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[key] = true;
        devices.SampleKeyboard(input, down, {});
        auto* gui = app.GetApplicationUI();
        if (gui && gui->ProcessInput(input))
        {
            return true;
        }
        flow.ProcessInput(input);
        return false;
    };
    press(SDL_SCANCODE_F9);
    CHECK(app.GetUIStack()->IsEmpty());
    app.SetDeveloperMode(true);
    try { app.GetAssetManager()->Mount(toy::Mount::Definitions, studio / "Missing"); CHECK(false); }
    catch (const std::logic_error&) {}
    CHECK(app.GetAssetManager()->ResolvePath(toy::Mount::Definitions, {}) == room->Paths().DataRoot());
    press(SDL_SCANCODE_F9);
    press(SDL_SCANCODE_F10);
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    CHECK(!std::filesystem::exists(studio / "Missing"));
    flow.ProcessInput({});
    press(SDL_SCANCODE_F9);
    CHECK(app.GetUIStack()->IsEmpty());
    toy::kit::gear::DebugMonitor::Attach(app);
    auto* ui = app.GetApplicationUI();
    press(SDL_SCANCODE_F9);
    press(SDL_SCANCODE_F10);
    CHECK(app.GetUIStack()->IsEmpty());
    auto& viewer = toy::kit::gear::SceneViewer::Attach(app, flow);
    CHECK(ui && ui == app.GetApplicationUI());
    CHECK(press(SDL_SCANCODE_F9));
    CHECK(!app.GetUIStack()->IsEmpty() && app.GetUIStack()->IsGamePaused());
    CHECK(press(SDL_SCANCODE_F10));
    CHECK(!viewer.HasSession());
    CHECK(press(SDL_SCANCODE_ESCAPE));
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    press(SDL_SCANCODE_F9);
    CHECK(!room->Go("Unknown") && !app.GetUIStack()->IsEmpty());
    try { room->EmitSignal("Test.Missing"); CHECK(false); }
    catch (const std::invalid_argument&) {}
    room->EmitSignal("Test.Exit");
    CHECK(!app.GetUIStack()->IsEmpty());
    flow.Update(.1f);
    CHECK(app.GetUIStack()->IsEmpty() && !app.GetUIStack()->IsGamePaused());
    auto finish = [&] {
        for (int i = 0; i < 5; ++i)
        {
            flow.Update(2);
        }
    };
    finish();
    flow.EmitSignal("Test.Exit");
    flow.Update(.1f);
    CHECK(flow.CurrentRegisteredID() == "Lobby");
    CHECK(flow.CurrentScene()->Paths().DataRoot() == studio);
    app.GetAssetManager()->Mount(toy::Mount::Definitions, studio);
    CHECK(press(SDL_SCANCODE_F9));
    CHECK(press(SDL_SCANCODE_ESCAPE));
    CHECK(flow.RequestChange("Room"));
    finish();
    CHECK(visits == 2);
    flow.RequestChange(room->CreateSceneReload());
    finish();
    CHECK(visits == 3);
    CHECK(press(SDL_SCANCODE_F9));
    CHECK(!app.GetUIStack()->IsEmpty());
    flow.Shutdown();
    app.GetAssetManager()->Mount(toy::Mount::Definitions, studio / "Missing");
    CHECK(!DefinitionPaths(*app.GetAssetManager()).Enabled());
    CHECK(!app.GetUIStack()->IsGamePaused() && !flow.RequestChange("Room"));
    CHECK(!press(SDL_SCANCODE_F9) && !press(SDL_SCANCODE_F10));
    std::filesystem::remove_all(studio);
}
} // namespace tests
