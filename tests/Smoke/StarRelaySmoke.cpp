#include "KitCore/ProjectPaths.h"
#include "KitCharacter/CharacterCatalog.h"
#include "Render/RenderBackendState.h"
#include "ToyLib.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "../../Game/StarRelay/Scenes/RunScene.h"
#include <iostream>
#include <cstdio>
#include <fstream>
#include <chrono>
#include "RelayDelivery.h"

#include "../../ToyLib/src/Input/InputRouter.h"

namespace game_entry::StarRelay {
struct RelayProbe
{
    static void Ready(RunScene& scene)
    {
        CHECK(scene.GetSceneLayoutDesc() && !scene.GetLayoutDocument());
        auto* env = scene.GetEnvironment();
        CHECK(env && env->IsCodeDefined() && env->Path().empty() && !env->SupportsPresets());
        const auto& settings = env->Settings();
        CHECK(settings.time.hour == 14 && settings.time.minute == 43 && !settings.time.running && settings.time.scale == 0.f);
        const auto* clock = scene.GetApp()->GetTimeOfDaySystem();
        CHECK(clock->GetHour() == 14 && clock->GetMinute() == 43 && !clock->IsRunning());
        CHECK(!scene.GetApp()->GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
        CHECK(settings.sky == toy::SkyMode::Weather && settings.weather.type == toy::WeatherType::CLEAR);
        CHECK(settings.fog.base.MaxDist == 200.f && settings.lighting.sun.Position == Vector3(0, 10, -20));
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
                CHECK(scene.collected < scene.stars.size() && !scene.CanDeliver());
                const auto* before = scene.FindPreviewTarget(scene.GetSceneLayoutDesc()->npcs.front().position);
                CHECK(!before || !before->prefab.Resolve());
                scene.hero->SetPosition(star.actor->GetPosition());
                scene.Tick(.016f);
            }
            CHECK(scene.collected == scene.stars.size() && scene.CanDeliver());
            const auto* target = scene.FindPreviewTarget(scene.GetSceneLayoutDesc()->npcs.front().position);
            CHECK(target && target->prefab.Resolve());
            auto* master = target->prefab.Resolve();
            CHECK(master->IsActive());
            scene.hero->SetPosition(master->GetPosition());
            scene.Tick(.016f);
            CHECK(scene.CurrentInteraction());
            press(false, true, true);
            CHECK(scene.round.Status() == State::Cleared && !scene.pulse.IsActive());
        }
        scene.Hud().UpdateValues();
        const auto& goal = scene.Hud().Text("Goal")->GetText();
        if (timeout)
        {
            CHECK(goal.starts_with("時間切れ"));
        }
        else
        {
            char expected[96];
            std::snprintf(expected, sizeof(expected), "お届け成功！　記録  %.2f 秒", scene.round.ScoreTime());
            CHECK(goal == expected);
        }
        router.Shutdown();
        SDL_CloseJoystick(pad);
        CHECK(SDL_DetachVirtualJoystick(id));
    }
};
}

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
        CHECK(!fs::exists(game / "KitGear"));
        if (timeout)
        {
            // 古いビルドの Studio を一時コピーで再現する。再開後も作品の定義だけを使う。
            auto dir = fs::current_path() / ("RelayStale-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            CHECK(fs::create_directory(dir));
            alternate = dir;
            fs::copy(game, dir / "StarRelay", fs::copy_options::recursive);
            game = dir / "StarRelay";
            const auto studio = game / "KitGear";
            for (const auto& root : {studio, game / "Assets"})
            {
                const auto dir = root / "Scenes/Run/Environments";
                fs::create_directories(dir);
                std::ofstream(dir / (root == studio ? "Old.json" : "Local.json")) << "{}";
            }
            auto extra = game_entry::StarRelay::MakeMaster();
            extra.id = "OldGuide";
            extra.stateGraph = "OldGuide";
            toy::kit::character::SaveCharacter(studio / "Characters", extra);
            CHECK(toy::kit::character::ScanCharacters(game).contains(extra.id));
            fs::create_directories(studio / "Scripts/Behaviors");
            std::ofstream(studio / "Scripts/Behaviors/Welcome.json") << "broken";
            fs::create_directories(studio / "BehaviorOverrides");
            std::ofstream(studio / "BehaviorOverrides/Toby.json") << "broken";
            std::ofstream(studio / "BehaviorOverrides/Master.json") << "broken";
        }
        toy::kit::ProjectPaths::Mount(*GetAssetManager(), game);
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
        if (timeout)
        {
            toy::kit::SceneEnvironment probe(*this, "", "Run");
            CHECK(probe.Presets() == std::vector<std::string>({"Default", "Local"}));
            CHECK(!probe.SwitchPreset("Old"));
            CHECK(!probe.SaveAs("KitGear/Scenes/Run/Environments/Unexpected.json", false));
        }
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
