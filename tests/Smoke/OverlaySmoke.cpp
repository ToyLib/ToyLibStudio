// 実ウィンドウでメイン画面と Scene Editor の併用、再作成、終了を検証する。
#include "TestSupport.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include "KitCore/GameFlow.h"
#include "GearDebug/DebugMonitor.h"
#include "GearEditor/SceneViewer.h"
#include "KitStudio/StudioPaths.h"
#include "Render/RenderBackendState.h"
#include "Render/VK/VKRenderer.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <string_view>

namespace {
struct OverlaySmoke final : toy::Application
{
    toy::kit::GameFlow flow{this};
    toy::ImGuiSystem::PanelHandle panel;
    toy::ImGuiSystem::PanelHandle borderProbe;
    toy::ImGuiSystem::PanelHandle child;
    int childDraws = 0;
    void OpenChild()
    {
        child = toy::ImGuiSystem::Get(*this)->OpenToolWindow("Behavior window probe",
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

    OverlaySmoke()
    {
        SetInitialVirtualResolution(320, 240);
        toy::DebugMonitor::Attach(*this);
        toy::kit::SceneViewer::Attach(*this);
        toy::kit::StudioPaths::MountProject(*GetAssetManager(), "Game/OniTaiji");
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
        CHECK(flow.RegisterScene<toy::kit::IScene>("Room"));
        CHECK(flow.SetInitialScene("Room"));
        flow.Update(2.f);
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

    void CyclePerformance(toy::DebugMonitor& monitor)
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

    void CheckColliderShortcut(toy::DebugMonitor& monitor)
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
        flow.Update(dt);
        auto* gui = toy::ImGuiSystem::Get(*this);
        auto* monitor = toy::DebugMonitor::Get(*this);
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
                if (toy::ImGuiSystem::Get(*this)->IsEditorHidden())
                {
                    ++hiddenDraws;
                }
            });
            flow.ToggleSceneSelector();
            CHECK(flow.IsSceneSelectorOpen());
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
            flow.ToggleSceneSelector();
            flow.ToggleSceneEditor();
            CHECK(flow.IsSceneEditorOpen());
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
                CHECK(red == flow.IsSceneEditorOpen());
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
            CHECK(flow.IsSceneEditorOpen());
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
            CHECK(flow.IsSceneEditorOpen());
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
            flow.ToggleSceneEditor();
            CHECK(!flow.IsSceneEditorOpen());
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
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            break;
        }
        }
    }

    void ShutdownGame() override { flow.Shutdown(); }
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
    CHECK(app.frame >= 27 && app.draws >= 12);
    std::cout << "OverlaySmoke passed (" << (app.UsesEditorWindow() ? "window" : "overlay") << ")\n";
}
