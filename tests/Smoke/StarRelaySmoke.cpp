#include "Render/RenderBackendState.h"
#include "ToyLib.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include "RelayDelivery.h"

#include "../../ToyLib/src/Input/InputRouter.h"

#if TOY_TEST_RELAY_DESIGNER
void CompareCourier(toy::Application&, const toy::InputState&);
#endif

namespace game_entry::StarRelay {
struct RelayProbe
{
    static void Ready(RunScene& scene)
    {
        CHECK(scene.GetSceneDesc() && scene.GetSceneDesc()->sourcePath.empty());
        auto* env = scene.GetEnvironment();
        CHECK(env && env->IsCodeDefined() && env->Path().empty() && !env->SupportsPresets());
        const auto& sky = env->Settings();
        CHECK(sky.hour == 14 && sky.minute == 43 && !sky.running && sky.timeScale == 0.f);
        const auto* clock = scene.GetApp()->GetTimeOfDaySystem();
        CHECK(clock->GetHour() == 14 && clock->GetMinute() == 43 && !clock->IsRunning());
        CHECK(!scene.GetApp()->GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
        CHECK(sky.sky == toy::SkyMode::Weather && sky.weather == toy::WeatherType::CLEAR);
        CHECK(sky.fog.MaxDist == 200.f && sky.sun.Position == Vector3(0, 10, -20));
        CHECK(scene.GetAudio().IsCodeDefined() && scene.GetAudio().Path().empty());
        CHECK(scene.GetAudio().Settings().mode == toy::kit::BGMMode::Stop);
        CHECK(scene.stars.size() == 8 && scene.spikes.size() == 3);
        CHECK(!scene.LayoutBlocked() && scene.NPCs().contains("Master"));
        CHECK(scene.CharacterNames().empty());
        CHECK(scene.Players().at("Toby").path.empty() && !scene.PlayerIssue("Toby"));
        CHECK(scene.HasCodeHud() && !scene.Hud().Empty());
        scene.ReloadHud();
        CHECK(scene.Hud().Panel("Header") && scene.Hud().Panel("Footer") && scene.Hud().Gauge("Pulse"));
        CHECK(scene.Hud().Text("Controls") && scene.Hud().Text("Deliver") && scene.Hud().Text("Goal"));
        CHECK(scene.Hud().Text("Score") && scene.Hud().Text("Score")->GetText().find("0 / 8") != std::string::npos);
        CHECK(scene.CheckScene().empty());
        CHECK(scene.hero && scene.collected == 0 && scene.pulseCooldown.IsReady());
        CHECK(scene.round.Status() == toy::kit::TimedRound::State::Ready);
    }

    static void Exercise(RunScene& scene, SDL_Window* window, bool timeout)
    {
        using State = toy::kit::TimedRound::State;
        CHECK(scene.hero && !scene.stars.empty() && !scene.spikes.empty());
        CHECK(scene.round.Status() == State::Ready);
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0xF00D;
        desc.product_id = 0xCAFE;
        desc.name = "Relay Test Pad";
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        auto id = SDL_AttachVirtualJoystick(&desc);
        CHECK(id);
        auto* pad = SDL_OpenJoystick(id);
        CHECK(pad);
        toy::InputSystem input;
        toy::detail::InputRouter router(input);
        router.Initialize(window);
        CHECK(input.LoadButtonConfig("ToyLib/Settings/InputConfig.json", "Game/Settings/System/InputConfig.json"));
        auto press = [&](bool right, bool a, bool y) {
            router.BeginFrame();
            CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, right));
            CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, a));
            CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_NORTH, y));
            SDL_UpdateJoysticks();
            router.Update();
            scene.ProcessInput(input.State());
        };
#if TOY_TEST_RELAY_DESIGNER
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
        CHECK(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_NORTH, true));
        SDL_UpdateJoysticks();
        router.BeginFrame();
        router.Update();
        CompareCourier(*scene.GetApp(), input.State());
#endif
        press(false, false, false);
        CHECK(scene.hero->IsGrounded());
        press(true, true, false);
        CHECK(scene.hero->GetVerticalVelocity() > 0);
        CHECK(scene.hero->IsMoving());
        scene.Tick(.016f);
        CHECK(scene.round.Playing());
        press(false, false, true);
        CHECK(!scene.hero->IsMoving() && scene.pulse.IsActive());
        scene.Tick(.1f);
        const auto elapsed = scene.round.Elapsed();
        const auto progress = scene.pulseCooldown.Progress();
        scene.UpdatePaused(1);
        CHECK(scene.round.Elapsed() == elapsed && scene.pulseCooldown.Progress() == progress);
        press(false, false, false);
        press(false, false, true);
        CHECK(scene.pulseCooldown.Progress() == progress);
        press(false, false, false);
        for (int i = 0; i < 100; ++i)
        {
            scene.Tick(.016f);
        }
        CHECK(!scene.pulse.IsActive());
        scene.hero->SetPosition(scene.spikes.front().actor->GetPosition());
        scene.Tick(.001f);
        CHECK(scene.protection.IsActive());
        CHECK(scene.round.ScoreTime() - scene.round.Elapsed() > 2.99);
        scene.hero->SetPosition(Vector3::Zero);
        for (int i = 0; i < 230; ++i)
        {
            scene.Tick(.016f);
        }
        CHECK(scene.pulseCooldown.IsReady());
        if (timeout)
        {
            for (int i = 0; i < 1600 && !scene.round.Finished(); ++i)
            {
                scene.Tick(.016f);
            }
            CHECK(scene.round.Status() == State::TimedOut);
        }
        else
        {
            CHECK(!scene.CanDeliver());
            for (const auto& star : scene.stars)
            {
                if (!star.actor)
                {
                    continue;
                }
                scene.hero->SetPosition(star.actor->GetPosition());
                scene.Tick(.016f);
            }
            CHECK(scene.CanDeliver());
            scene.hero->SetPosition(Vector3::Zero);
            scene.Tick(.016f);
            press(false, true, true);
            CHECK(scene.round.Status() == State::Cleared && !scene.pulse.IsActive());
        }
        scene.Hud().UpdateValues();
        CHECK(scene.Hud().Text("Goal")->GetText().starts_with(timeout ? "時間切れ" : "お届け成功"));
        router.Shutdown();
        SDL_CloseJoystick(pad);
        CHECK(SDL_DetachVirtualJoystick(id));
    }
};
}

#if TOY_TEST_RELAY_DESIGNER
void CheckDesignerRuntime(toy::Application& app);
#endif

struct RelaySmoke final : toy::Application
{
    toy::kit::GameFlow flow{this};
    game_entry::StarRelay::RunScene* scene = nullptr;
    int created = 0;
    int frame = 0;
    bool timeout = false;
    std::filesystem::path alternate;
    ~RelaySmoke() override
    {
        if (!alternate.empty())
        {
            std::error_code ec;
            std::filesystem::remove_all(alternate, ec);
        }
    }
    void Mount()
    {
        namespace fs = std::filesystem;
        fs::path game = "Game/StarRelay";
        CHECK(!fs::exists(game / "Studio"));
        if (timeout)
        {
            // Exercise the opposite language pair in a private copy of the real game.
            auto dir = fs::current_path() / ("RelayPair-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            CHECK(fs::create_directory(dir));
            alternate = dir;
            fs::copy(game, dir / "StarRelay", fs::copy_options::recursive);
            game = dir / "StarRelay";
            const auto overrides = game / "Studio/BehaviorOverrides";
            fs::create_directories(overrides);
            const auto catalog = toy::kit::runtime::CharacterRegistry::Catalog("StarRelay");
            auto switchLanguage = [&](const std::string& actor, const std::string& language) {
                const auto& original = catalog.nativeGraphs.at(catalog.assignments.at(actor));
                auto alternateGraph = original;
                alternateGraph.states.back().implementation = language;
                const auto patch = overrides / (actor + ".json");
                std::ofstream(patch) << toy::kit::runtime::BehaviorOverrides(original, alternateGraph);
                CHECK(toy::kit::runtime::ApplyOverrides(original, patch).states.back().implementation == language);
            };
            switchLanguage("Toby", "Lua");
            switchLanguage("Master", "C++");
        }
        toy::kit::StudioPaths::MountProject(*GetAssetManager(), game);
    }
    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        // Automated smoke runs do not need a display refresh to advance.
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
#if TOY_TEST_RELAY_DESIGNER
        CheckDesignerRuntime(*this);
        GetActorManager()->Finalize();
#endif
        CheckRelayDelivery(*this);
        GetActorManager()->Finalize();
        CHECK(flow.RegisterScene("Run", [this] {
            auto run = std::make_unique<game_entry::StarRelay::RunScene>();
            scene = run.get();
            ++created;
            return run;
        }));
        flow.EnablePauseMenu({.restart = true});
        CHECK(flow.SetInitialScene("Run"));
    }
    void UpdateGame(float) override
    {
        using game_entry::StarRelay::RelayProbe;
        flow.Update(.1f);
        if (++frame == 15)
        {
            RelayProbe::Ready(*scene);
            RelayProbe::Exercise(*scene, GetSDLWindow(), timeout);
        }
        if (frame == 17)
        {
            CHECK(flow.RequestRestart());
        }
        if (frame == 45)
        {
            CHECK(created == 2);
            RelayProbe::Ready(*scene);
            SDL_Event event{};
            event.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&event));
        }
    }
    void ShutdownGame() override { flow.Shutdown(); }
};

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xF00D/0xCAFE");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    RelaySmoke app;
    app.timeout = argc > 2 && std::string_view(argv[2]) == "--timeout";
    app.Mount();
    if (!app.Initialize())
    {
        return 1;
    }
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 45);
    std::cout << "StarRelaySmoke passed\n";
}
