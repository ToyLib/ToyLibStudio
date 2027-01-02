#include "KitScene/Environment/EnvironmentDocument.h"
#include "Environment/EnvironmentSystem.h"
#include "KitScene/Environment/SceneEnvironment.h"
// 実ウィンドウでメイン画面と Scene Editor の併用、再作成、終了を検証する。
#include "TestSupport.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitScenario/ScenarioJson.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include "KitCore/Flow/GameFlow.h"
#include "UI/UIStack.h"
#include "Input/ToolShortcuts.h"
#include "GearDebug/DebugMonitor.h"
#include "GearEditor/SceneViewer.h"
#include "../../Game/ProjectData.h"
#include "Render/RenderBackendState.h"
#include "Render/VK/VKRenderer.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <fstream>
#include <string_view>

namespace gear = toy::kit::gear;

namespace {
struct OverlaySmoke final : toy::Application
{
    toy::kit::GameFlow flow{this};
    gear::SceneViewer* viewer{};
    gear::ImGuiSystem::PanelHandle panel;
    gear::ImGuiSystem::PanelHandle borderProbe;
    gear::ImGuiSystem::PanelHandle child;
    int childDraws = 0;
    void OpenChild()
    {
        child = gear::ImGuiSystem::Get(*this)->OpenToolWindow("Behavior window probe",
            [this] { ++childDraws; ImGui::TextUnformatted("Draft"); },
            [this] { child.reset(); }, [] { CHECK(false); });
        CHECK(child);
    }
    int borderChecks = 0;
    int frame = 0;
    int draws = 0;
    int hiddenDraws = 0;
    bool monitorWindowRendered = false;
    uint64_t generation = 0;
    VkDevice device{};
    bool vsync{};
    bool previousColliders{};
    std::filesystem::path environmentDirectory;

    OverlaySmoke()
    {
        SetInitialVirtualResolution(320, 240);
        gear::DebugMonitor::Attach(*this);
        viewer = &gear::SceneViewer::Attach(*this, flow, "Room");
        game_entry::ProjectData::Mount(*GetAssetManager(), "Game/OniTaiji");
    }

    void InitGame() override
    {
        CHECK(IsDeveloperMode());
        CHECK(GetRenderer()->GetVirtualWidth() == 320 && GetRenderer()->GetVirtualHeight() == 240);
        // macOS で画面がスリープ中でも GL のフレーム提示待ちで停止しないようにする。
#if TOY_ENABLE_OPENGL
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
        struct Room final : toy::kit::IScene
        {
            Room() : IScene("Room") {}
            void DefineWorld() override
            {
                toy::kit::PhaseDesc phases;
                phases.initial = "Storm";
                auto& storm = phases.phases["Storm"];
                storm.weather = toy::WeatherType::STORM;
                storm.time = toy::kit::PhaseTime{18, 0, 4};
                SetPhases(std::move(phases));
            }
        };
        environmentDirectory = std::filesystem::temp_directory_path() /
            ("OverlayEnvironment_" + std::to_string(SDL_GetTicksNS()));
        CHECK(std::filesystem::create_directory(environmentDirectory));
        const toy::kit::DefinitionPaths paths("Game/OniTaiji", {environmentDirectory, {}});
        paths.Mount(*GetAssetManager());
        const auto file = paths.Resolve(toy::kit::DefinitionPaths::EnvironmentPreset("Room", "Default"));
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file) << toy::kit::EnvironmentJson({.time = {.hour = 12, .running = false}});
        CHECK(flow.RegisterScene("Room", [] { return std::make_unique<Room>(); }));
        struct CodeLobby final : toy::kit::IScene
        {
            CodeLobby() : IScene("Lobby") {}
            void DefineEnvironment() override
            {
                SetEnvironment({.time = {.hour = 9}});
                SetAudio({.mode = toy::kit::BGMMode::Continue});
            }
            void DefineWorld() override
            {
                SetLayout({});
                toy::kit::PhaseDesc phases;
                phases.initial = "Arrival";
                phases.phases["Arrival"] = {};
                phases.phases["Evening"].time = toy::kit::PhaseTime{18, 0, 0};
                SetPhases(std::move(phases));
            }
            void DefineUI() override { SetHudLayout({.id = "Lobby"}); }
        };
        CHECK(flow.RegisterScene<CodeLobby>("Lobby"));
        CHECK((flow.RegisteredSceneIDs() == std::vector<std::string>{"Room", "Lobby"}));
        CHECK(flow.SetInitialScene("Room"));
        CHECK(!viewer->HasSession());
        flow.Update(2.f);
        CHECK(viewer->HasSession() && GetUIStack()->IsGamePaused());
        auto& environment = flow.CurrentScene()->Editing().Environment();
        const auto baseline = environment.Runtime().Settings();
        auto& clock = *GetTimeOfDaySystem();
        CHECK(clock.GetHour() == 12 && environment.Runtime().CurrentWeather() == toy::WeatherType::STORM);
        CHECK(baseline.weather.type == toy::WeatherType::CLEAR && !environment.HasUnsavedChanges());
        environment.Runtime().Settings().time.hour = (baseline.time.hour + 1) % 24;
        environment.Runtime().Apply(true, environment.Runtime().CurrentWeather());
        CHECK(clock.GetHour() == 13 && environment.Runtime().CurrentWeather() == toy::WeatherType::STORM);
        CHECK(environment.HasUnsavedChanges());
        PressEditorKey(SDL_SCANCODE_F10);
        CHECK(!viewer->HasSession());
        CHECK(environment.Runtime().Settings() == baseline && !environment.HasUnsavedChanges());
        CHECK(clock.GetHour() == 12 && environment.Runtime().CurrentWeather() == toy::WeatherType::STORM);
        clock.Update(2);
        CHECK(clock.GetHour() == 15);
        auto* system = GetEnvironmentSystem();
        system->SetWeather(toy::WeatherType::CLEAR);
        system->TransitionWeather(toy::WeatherType::STORM, 1.f, 5.f);
        PressEditorKey(SDL_SCANCODE_F10);
        CHECK(viewer->HasSession() && !environment.HasUnsavedChanges());
        environment.Runtime().Settings().lighting.intensity = .75f;
        environment.Runtime().Apply(false, environment.Runtime().CurrentWeather());
        CHECK(system->WeatherFadeRemaining() == 5.f && system->State().dome.lightning == 0.f);
        environment.Runtime().Settings().time.hour = 8;
        environment.Runtime().Settings().weather.type = toy::WeatherType::SNOW;
        environment.Runtime().Apply(true);
        CHECK(clock.GetHour() == 8 && environment.Runtime().CurrentWeather() == toy::WeatherType::SNOW);
        CHECK(environment.Save());
        PressEditorKey(SDL_SCANCODE_F10);
        CHECK(clock.GetHour() == 15 && environment.Runtime().CurrentWeather() == toy::WeatherType::STORM);
        CHECK(system->WeatherFadeRemaining() == 5.f && system->State().dome.lightning == 0.f);
        clock.Update(2);
        CHECK(clock.GetHour() == 18 && !clock.IsRunning());
        std::ifstream saved(file);
        const auto stored = toy::kit::ParseEnvironment(std::string(std::istreambuf_iterator<char>(saved), {}));
        CHECK(stored.time.hour == 8 && stored.weather.type == toy::WeatherType::SNOW);

        if (auto* vk = dynamic_cast<toy::VKRenderer*>(GetRenderer()))
        {
            const auto info = vk->GetOverlayDevice();
            CHECK(info.device && info.queue && info.imageCount && info.framesInFlight);
            CHECK(!vk->GetOverlayFrame().commands);
            device = info.device;
            generation = info.generation;
            vsync = vk->IsVSyncEnabled();
        }
    }

    void PressTab()
    {
        SDL_Event key{};
        key.key.windowID = SDL_GetWindowID(GetSDLWindow());
        key.key.scancode = SDL_SCANCODE_TAB;
        key.key.key = SDLK_TAB;
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.down = true;
        CHECK(SDL_PushEvent(&key));
        key.type = SDL_EVENT_KEY_UP;
        key.key.down = false;
        CHECK(SDL_PushEvent(&key));
    }

    void CloseWindow(std::string_view title)
    {
        int count = 0;
        auto windows = SDL_GetWindows(&count);
        SDL_Event close{};
        close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        for (int i = 0; i < count; ++i)
        {
            if (std::string_view(SDL_GetWindowTitle(windows[i])) == title)
            {
                close.window.windowID = SDL_GetWindowID(windows[i]);
            }
        }
        SDL_free(windows);
        CHECK(close.window.windowID && SDL_PushEvent(&close));
    }

    void PressEditorKey(SDL_Scancode key, SDL_Scancode modifier = SDL_SCANCODE_UNKNOWN)
    {
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[key] = true;
        if (modifier != SDL_SCANCODE_UNKNOWN)
        {
            down[modifier] = true;
        }
        devices.SampleKeyboard(input, down, {});
        CHECK(GetApplicationUI()->ProcessInput(input));
    }

    void CyclePerformance(gear::DebugMonitor& monitor)
    {
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[SDL_SCANCODE_F3] = true;
        for (int i = 0; i < 2; ++i)
        {
            devices.SampleKeyboard(input, down, {});
            monitor.ProcessInput(input);
        }
    }

    void CheckColliderShortcut(gear::DebugMonitor& monitor)
    {
        // SDL_PushEvent では物理キー状態が変わらないため、押下と長押しを直接サンプリングする。
        toy::detail::InputDevices devices;
        toy::InputState input;
        bool down[SDL_SCANCODE_COUNT]{};
        down[SDL_SCANCODE_F6] = true;
        const bool before = AreCollidersVisible();
        const bool lines = AreDebugLinesVisible();
        for (int i = 0; i < 2; ++i)
        {
            devices.SampleKeyboard(input, down, {});
            monitor.ProcessInput(input);
            CHECK(AreCollidersVisible() != before && AreDebugLinesVisible() == lines);
        }
        monitor.SetCollidersVisible(before);
        CHECK(monitor.AreCollidersVisible() == before);
    }

    void PressShortcut(SDL_Scancode code)
    {
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.windowID = SDL_GetWindowID(GetSDLWindow());
        key.key.scancode = code;
        CHECK(SDL_PushEvent(&key));
    }

    void UpdateGame(float dt) override
    {
        // Update runs outside the renderer's command recording interval.
        if (auto* vk = dynamic_cast<toy::VKRenderer*>(GetRenderer()))
        {
            CHECK(!vk->GetOverlayFrame().commands);
        }
        flow.Update(frame >= 27 ? 2.f : dt);
        auto* gui = gear::ImGuiSystem::Get(*this);
        auto* monitor = gear::DebugMonitor::Get(*this);
        CHECK(gui && monitor);
        // Scene updates reapply their own settings. Keep both stages active across resizes.
        if (toy::RenderBackendState::Get().IsVK())
        {
            GetRenderer()->SetPostEffect({{toy::PostEffectType::Sepia}, {toy::PostEffectType::CRT}});
        }
        // 別ウィンドウは 10〜30 Hz で描画する。F4 再表示後の複数フレームを観測する。
        if (frame >= 24)
        {
            const auto& stats = GetCompletedFrameStats();
            CHECK(stats.DeveloperUITimeMs >= stats.AuxiliaryUITimeMs);
            monitorWindowRendered |= stats.AuxiliaryUITimeMs > 0;
        }
        switch (frame++)
        {
        case 0:
            CheckColliderShortcut(*monitor);
            CyclePerformance(*monitor);
            CHECK(monitor->IsEnabled() && !monitor->IsProfilerVisible());
            CHECK(!monitor->IsDetailsEnabled() && !gui->HasMonitorWindow());
            GetRenderer()->SetGpuProfileMode(toy::GpuProfileMode::Passes);
            panel = gui->RegisterPanel([this] {
                CHECK(ImGui::GetIO().BackendRendererUserData);
                const auto tools = GetRenderer()->GetUIScaleInfo(1280, 720);
                CHECK(ImGui::GetIO().DisplayFramebufferScale.x == tools.scale);
                CHECK(tools.scale != GetRenderer()->GetUIScaleInfo().scale);
                ImGui::Begin("Overlay smoke");
                ImGui::Text("Frame %d", frame);
                ImGui::End();
                if (frame == 6 || frame == 10)
                {
                    const auto* help = ImGui::FindWindowByName("Shortcuts (F1)");
                    CHECK(help && help->WasActive == (frame == 6));
                    const auto* volume = ImGui::FindWindowByName("Volume (F2)");
                    CHECK(volume && volume->WasActive);
                }
                ++draws;
                if (gear::ImGuiSystem::Get(*this)->IsEditorHidden())
                {
                    ++hiddenDraws;
                }
            });
            PressEditorKey(SDL_SCANCODE_F9);
            CHECK(GetUIStack()->IsGamePaused());
            PressShortcut(SDL_SCANCODE_F2);
            break;
        case 2:
            CHECK(!gui->HasMonitorWindow());
            CyclePerformance(*monitor);
            CHECK(monitor->IsProfilerVisible() && !monitor->IsDetailsEnabled());
            monitor->SetDetailsEnabled(true);
            break;
        case 3:
            OpenChild();
            PressShortcut(SDL_SCANCODE_F1);
            CHECK(draws > 0 && monitor->IsEnabled() && monitor->IsDetailsEnabled());
            CHECK(gui->HasMonitorWindow() == UsesEditorWindow());
            CyclePerformance(*monitor);
            CHECK(!monitor->IsEnabled() && !monitor->IsProfilerVisible() && monitor->IsDetailsEnabled());
            CHECK(GetRenderer()->GetGpuProfile().mode == toy::GpuProfileMode::Off);
            PressEditorKey(SDL_SCANCODE_F9);
            PressEditorKey(SDL_SCANCODE_F10);
            CHECK(viewer->HasSession());
            CHECK(!flow.RequestChange("Missing") && viewer->HasSession());
            // 編集パネルの後でゲーム画面の前景を確認する。Tab 非表示中と終了後も検査する。
            borderProbe = gui->RegisterPanel([this] {
                bool red = false;
                for (const auto& vertex : ImGui::GetForegroundDrawList()->VtxBuffer)
                {
                    if (vertex.col == IM_COL32(255, 48, 48, 230))
                    {
                        red = true;
                    }
                }
                CHECK(red == viewer->HasSession());
                ++borderChecks;
            });
            break;
        case 6:
            CHECK(gui->HasToolWindow() && childDraws > 0);
            gui->RaiseToolWindow();
            CloseWindow("Behavior window probe");
            PressShortcut(SDL_SCANCODE_F1);
            CHECK(!monitor->IsEnabled() && monitor->IsDetailsEnabled());
            CHECK(gui->HasMonitorWindow() == UsesEditorWindow());
            monitor->SetEnabled(true);
            CyclePerformance(*monitor);
            CHECK(monitor->IsProfilerVisible());
            GetRenderer()->SetGpuProfileMode(toy::GpuProfileMode::Passes);
            CHECK(gui->HasEditorWindow() == UsesEditorWindow());
            PressTab();
            CHECK(SDL_SetWindowSize(GetSDLWindow(), 960, 540));
            break;
        case 10:
            CHECK(!child && !gui->HasToolWindow());
            OpenChild();
            CHECK(gui->IsEditorHidden() == !UsesEditorWindow());
            CHECK(viewer->HasSession());
            PressTab();
            CHECK(SDL_SetWindowSize(GetSDLWindow(), 1024, 576));
            break;
        case 12:
            CHECK(gui->HasToolWindow());
            child.reset();
            if (UsesEditorWindow())
            {
                CloseWindow("Debug Monitor (F4)");
            }
            break;
        case 14:
        {
            CHECK(!gui->IsEditorHidden());
            const auto mode = GetRenderer()->GetGpuProfile().mode;
            CHECK(viewer->HasSession());
            if (UsesEditorWindow())
            {
                CHECK(!monitor->IsDetailsEnabled());
            }
            else
            {
                monitor->SetDetailsEnabled(false);
            }
            CHECK(monitor->IsEnabled() && GetRenderer()->GetGpuProfile().mode == mode);
            CHECK((hiddenDraws > 0) == !UsesEditorWindow());
            PressTab();
            break;
        }
        case 18:
            CHECK(!gui->HasToolWindow());
            CHECK(!gui->HasMonitorWindow());
            CHECK(gui->IsEditorHidden() == !UsesEditorWindow());
            if (auto* vk = dynamic_cast<toy::VKRenderer*>(GetRenderer()))
            {
                const auto info = vk->GetOverlayDevice();
                CHECK(info.device == device && info.generation > generation);
                generation = info.generation;
                vk->SetVSync(!vsync);
            }
            PressEditorKey(SDL_SCANCODE_F10);
            CHECK(!viewer->HasSession());
            panel.reset();
            {
                const auto& profile = GetRenderer()->GetGpuProfile();
                if (profile.mode != toy::GpuProfileMode::Off)
                {
                    CHECK(profile.latest.frame > 0);
                }
                monitor->SetEnabled(false);
                CHECK(profile.mode == toy::GpuProfileMode::Off && !profile.latest.frame);
            }
            PressShortcut(SDL_SCANCODE_F2);
            break;
        case 19:
            CyclePerformance(*monitor);
            CHECK(monitor->IsEnabled() && !monitor->IsProfilerVisible());
            break;
        case 20:
            CyclePerformance(*monitor);
            CHECK(monitor->IsProfilerVisible());
            break;
        case 21:
        {
            CHECK(!gui->HasMonitorWindow() && !gui->HasEditorWindow() && !gui->HasToolWindow());
            const auto& stats = GetCompletedFrameStats();
            CHECK(stats.DeveloperUITimeMs > 0 && stats.AuxiliaryUITimeMs == 0);
            CHECK(stats.DeltaTimeMs > 0 && stats.FPS > 0 && stats.UpdateTotalTimeMs > 0);
            CHECK(stats.RenderWaitTimeMs >= 0 && stats.FrameLimitTimeMs >= 0);
            CHECK(stats.DeveloperUITimeMs + stats.UpdateTotalTimeMs + stats.RenderTimeMs +
                  stats.RenderWaitTimeMs + stats.FrameLimitTimeMs <= stats.DeltaTimeMs + .05f);
            CyclePerformance(*monitor);
            CHECK(!monitor->IsEnabled());
            break;
        }
        case 22:
            if (auto* vk = dynamic_cast<toy::VKRenderer*>(GetRenderer()))
            {
                CHECK(vk->GetOverlayDevice().generation > generation);
                generation = vk->GetOverlayDevice().generation;
                vk->SetVSync(vsync);
            }
            CHECK(borderChecks >= 16);
            borderProbe.reset();
            CHECK(!gui->HasEditorWindow() && !gui->IsEditorHidden());
            monitor->SetDetailsEnabled(true);
            CHECK(!monitor->IsEnabled());
            CHECK(!GetRenderer()->GetGpuProfile().latest.frame);
            break;
        case 26:
        {
            CHECK(gui->HasMonitorWindow() == UsesEditorWindow());
            CHECK(!gui->HasEditorWindow());
            CHECK(monitorWindowRendered == UsesEditorWindow());
            if (auto* vk = dynamic_cast<toy::VKRenderer*>(GetRenderer()))
            {
                const auto info = vk->GetOverlayDevice();
                CHECK(info.device == device && info.generation > generation);
                CHECK(info.colorFormat != VK_FORMAT_UNDEFINED && info.depthFormat != VK_FORMAT_UNDEFINED);
            }
            monitor->SetEnabled(false);
            PressEditorKey(SDL_SCANCODE_F10);
            PressEditorKey(SDL_SCANCODE_F9);
            CHECK(viewer->HasSession() && GetUIStack()->IsGamePaused());
            // F9 の描画後に次フレームの操作を予約。キャンセル後の破棄操作は無効。
            panel = gui->RegisterPanel([this] {
                auto* window = ImGui::FindWindowByName(toy::shortcut::Selector.Title().c_str());
                CHECK(window);
                switch (frame)
                {
                case 27:
                case 31:
                    ImGui::ActivateItemByID(window->GetID("Reload Current"));
                    break;
                case 28:
                    ImGui::ActivateItemByID(window->GetID("Cancel"));
                    break;
                case 29:
                case 32:
                    ImGui::ActivateItemByID(window->GetID("Discard and continue"));
                    break;
                }
            });
            break;
        }
        case 30:
            CHECK(flow.IsSceneReady() && viewer->HasSession() && GetUIStack()->IsGamePaused());
            break;
        case 33:
            CHECK(!flow.IsSceneReady() && !viewer->HasSession() && !GetUIStack()->IsGamePaused());
            panel.reset();
            break;
        case 37:
            CHECK(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Room" && !viewer->HasSession());
            PressEditorKey(SDL_SCANCODE_F9);
            break;
        // 再表示直後は ImGui の自動サイズ調整でリストがクリップされるため、2 フレーム描画してから選択する。
        case 39:
            CHECK(GetUIStack()->IsGamePaused());
            panel = gui->RegisterPanel([] {
                auto* window = ImGui::FindWindowByName(toy::shortcut::Selector.Title().c_str());
                CHECK(window && !window->DC.ChildWindows.empty());
                ImGui::ActivateItemByID(window->DC.ChildWindows.front()->GetID("Lobby"));
            });
            break;
        case 40:
            panel.reset();
            break;
        case 41:
            CHECK(!flow.IsSceneReady() && !GetUIStack()->IsGamePaused());
            break;
        case 45:
        {
            CHECK(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Lobby");
            CHECK(!GetUIStack()->IsGamePaused());
            PressEditorKey(SDL_SCANCODE_F10);
            CHECK(viewer->HasSession() && !flow.RequestChange("Missing") && viewer->HasSession());
            break;
        }
        case 46:
        {
            // C++ の配置を JSON 下書きに変換せず、他のタブを描画してから閉じる。
            CHECK(viewer->HasSession() && flow.CurrentScene()->GetSceneLayoutDesc() && !flow.CurrentScene()->Editing().Layout());
            CHECK(flow.RequestChange("Lobby") && !viewer->HasSession());
            CHECK(flow.RequestChange("Room") && !GetUIStack()->IsGamePaused());
            break;
        }
        case 47:
            previousColliders = monitor->AreCollidersVisible();
            PressShortcut(SDL_SCANCODE_F1);
            panel = gui->RegisterPanel([this] {
                if (frame == 50)
                {
                    auto* help = ImGui::FindWindowByName(toy::shortcut::Help.Title().c_str());
                    CHECK(help && help->WasActive);
                    ImGui::ActivateItemByID(help->GetID(toy::shortcut::Colliders.name));
                }
            });
            break;
        case 52:
        {
            panel.reset();
            CHECK(monitor->AreCollidersVisible() != previousColliders);
            CHECK(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Room" && !viewer->HasSession());
            CHECK(flow.RequestChange("Lobby"));
            break;
        }
        case 57:
        {
            CHECK(flow.IsSceneReady() && flow.CurrentScene()->Phases().Current() == "Arrival");
            PressEditorKey(SDL_SCANCODE_F9);
            panel = gui->RegisterPanel([this] {
                const ImGuiKey keys[] = {ImGuiKey_RightArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow,
                                         ImGuiKey_DownArrow, ImGuiKey_Enter};
                const int n = frame - 60;
                if (n >= 0 && n < 10) ImGui::GetIO().AddKeyEvent(keys[n / 2], n % 2 == 0);
            });
            break;
        }
        case 74:
        {
            panel.reset();
            CHECK(flow.IsSceneReady() && flow.CurrentScene()->Phases().Current() == "Evening");
            CHECK(flow.CurrentRegisteredID() == "Lobby" && !GetUIStack()->IsGamePaused());
            PressEditorKey(SDL_SCANCODE_F10, SDL_SCANCODE_LSHIFT);
            toy::kit::ScenarioPlayer player;
            auto script = toy::kit::ParseScenario(R"({"eventID":"LiveTest","start":"offer","nodes":[
                {"id":"offer","text":"Choose","choices":[{"text":"Yes"},{"text":"No"}]}]})");
            player.Play(flow.GetEventBus(), [](const auto&, auto decide) { decide(1); }, std::move(script), {});
            flow.GetEventBus().Dispatch();
            break;
        }
        case 80:
        {
            CHECK(gui->HasToolWindow() && !GetUIStack()->IsGamePaused());
            const auto history = flow.WatchPhases();
            CHECK(!history->Records().empty());
            const auto& last = history->Records().back();
            CHECK(last.decision.state.phase == "Evening");
            CHECK(last.event.name == "Scenario.Finished" && last.event.scenario);
            CHECK(last.event.scenario->lineID == "offer" && last.event.scenario->selection->choice == "No");
            CHECK(std::filesystem::path(last.location.file_name()).filename() == "ScenarioPlayer.cpp");
            PressEditorKey(SDL_SCANCODE_F10, SDL_SCANCODE_RSHIFT);
            break;
        }
        case 83:
        {
            CHECK(!gui->HasToolWindow());
            PressEditorKey(SDL_SCANCODE_F10);
            PressEditorKey(SDL_SCANCODE_F9);
            CHECK(viewer->HasSession() && GetUIStack()->IsGamePaused());
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            break;
        }
        }
    }

    void ShutdownGame() override
    {
        flow.Shutdown();
        std::filesystem::remove_all(environmentDirectory);
        CHECK(!viewer->HasSession() && !GetUIStack()->IsGamePaused());
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    OverlaySmoke app;
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 74 && app.draws >= 12);
    std::cout << "OverlaySmoke passed (" << (app.UsesEditorWindow() ? "window" : "overlay") << ")\n";
}
