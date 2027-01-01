#pragma once
#include "CharacterRendering.h"
#include "../../ToyLib/src/Input/InputRouter.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "TestSupport.h"
#include <cstdio>

namespace game_entry {
struct RelayProbe
{
    static void Ready(auto& scene, bool gear = false)
    {
        CHECK(scene.GetSceneLayoutDesc() && (scene.Editing().Layout() != nullptr) == gear);
        auto* env = scene.GetEnvironment();
        CHECK(env && env->IsCodeDefined() != gear);
        if (gear)
        {
            const auto& document = scene.Editing().Environment().Document();
            CHECK(!document.Path().empty() && document.SupportsPresets());
        }
        const auto& settings = env->Runtime().Settings();
        CHECK(settings.time.hour == 14 && settings.time.minute == 43 && !settings.time.running && settings.time.scale == 0.f);
        const auto* clock = scene.GetApp()->GetTimeOfDaySystem();
        CHECK(clock->GetHour() == 14 && clock->GetMinute() == 43 && !clock->IsRunning());
        CHECK(!scene.GetApp()->GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
        CHECK(settings.sky == toy::SkyMode::Weather && settings.weather.type == toy::WeatherType::CLEAR);
        CHECK(settings.fog.base.MaxDist == 200.f && settings.lighting.sun.Position == Vector3(0, 10, -20));
        CHECK(scene.HasCodeAudio() != gear && scene.Editing().Audio().Path().empty() != gear);
        CHECK(scene.GetAudio().Settings().mode == toy::kit::BGMMode::Stop);
        const auto count = gear ? std::ranges::distance(scene.GetSceneLayoutDesc()->Markers().Group("Stars")) : 8;
        CHECK(count > 0 && std::ssize(scene.stars) == count && scene.spikes.size() == 3);
        CHECK(!scene.LayoutBlocked() && scene.NPCs().contains("Master"));
        CHECK(scene.CharacterNames().empty() != gear);
        CHECK(scene.Players().at("Toby").path.empty() != gear && !scene.PlayerIssue("Toby"));
        CHECK(scene.HasCodeHud() != gear && !scene.Hud().Empty());
        scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud);
        CHECK(scene.Hud().Panel("Header") && scene.Hud().Panel("Footer") && scene.Hud().Gauge("Pulse"));
        CHECK(scene.Hud().Text("Controls") && scene.Hud().Text("InteractionHint") && scene.Hud().Text("Goal"));
        CHECK(scene.Hud().Text("Score") && scene.Hud().Text("Score")->GetText().find("0 / " + std::to_string(count)) != std::string::npos);
        CHECK(scene.CheckScene().empty());
        CHECK(scene.hero && scene.collected == 0 && scene.pulseCooldown.IsReady());
        tests::CheckCharacterRendering(*scene.hero, true, 1.01f);
        CHECK(scene.round.Status() == toy::kit::TimedRound::State::Ready);
    }

    static void Exercise(auto& scene, SDL_Window* window, bool timeout)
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
            tests::CheckCharacterRendering(*master, false, 1.f);
            auto& runtime = scene.GetEnvironment()->Runtime();
            auto& rendering = runtime.Settings().characterRendering;
            const auto original = rendering;
            rendering.defaults.toon = true;
            rendering.defaults.outlineFactor = 1.05f;
            runtime.Apply(false);
            tests::CheckCharacterRendering(*master, true, 1.05f);
            tests::CheckCharacterRendering(*scene.hero, true, 1.01f);
            rendering = original;
            runtime.Apply(false);
            tests::CheckCharacterRendering(*master, false, 1.f);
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
