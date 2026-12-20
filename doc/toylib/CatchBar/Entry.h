#pragma once
#include "ToyLib.h"
#include <algorithm>
#include <cmath>

namespace game_entry::CatchBar {
inline constexpr char DisplayName[] = "Catch Bar";
inline constexpr int VirtualWidth = 1280, VirtualHeight = 720;

struct Round
{
    float seconds = 0;
    int hits = 0;
    int pass = -1;
    bool Won() const { return hits == 3; }
    bool Finished() const { return Won() || seconds >= 10; }
    float X() const { return 640 + 480 * std::cos(seconds * 3.14159265f); }
    void Press()
    {
        if (Finished())
        {
            *this = {};
            return;
        }
        // 中央を横切るたびに最大 1 点。
        if (pass != int(seconds) && std::abs(X() - 640) <= 90)
        {
            pass = int(seconds);
            ++hits;
        }
    }
};

// バーを操作して落下物を受け止めるサンプルの起動と進行を担当する。
class Application final : public toy::Application
{
    Round round;
    toy::SpriteComponent* cursor{};
    toy::SpriteComponent* zone{};
    toy::SpriteComponent* score{};
    toy::SpriteComponent* timeBar{};

    void InitGame() override
    {
        auto* hud = GetActorManager()->Create<toy::Actor>();
        auto box = [&](int order, float x, float y, float w, float h, Vector3 color) {
            auto* sprite = hud->CreateComponent<toy::SpriteComponent>(order, toy::VisualLayer::UI);
            sprite->SetTexture(GetAssetManager()->GetWhite1x1Texture());
            sprite->SetOffset(Vector3(x, y, 0));
            sprite->SetScale(w, h);
            sprite->SetColor(color);
            return sprite;
        };
        box(100, 0, 0, 1280, 720, Vector3{.04f,.06f,.12f});
        box(101, 160, 355, 960, 10, Vector3{.2f,.3f,.45f});
        zone = box(102, 550, 285, 180, 150, Vector3{.1f,.45f,.85f});
        cursor = box(103, 1114, 300, 12, 120, Vector3::One);
        score = box(104, 160, 500, 1, 28, Vector3{.1f,.9f,.6f});
        timeBar = box(105, 160, 200, 960, 8, Vector3{1,.75f,.25f});
    }
    void ProcessInput(const toy::InputState& input) override
    {
        if (input.Keyboard.Pressed(toy::Key::Space))
        {
            round.Press();
        }
    }
    void UpdateGame(float dt) override
    {
        if (!round.Finished())
        {
            round.seconds += dt;
        }
        cursor->SetOffset(Vector3(round.X() - 6, 300, 0));
        score->SetVisible(round.hits > 0);
        score->SetScale(320.f * round.hits, 28);
        timeBar->SetScale(960.f * std::max(0.f, 1 - round.seconds / 10), 8);
        zone->SetColor(round.Won() ? Vector3(.1f,.8f,.4f) :
                       round.Finished() ? Vector3(.9f,.2f,.2f) : Vector3(.1f,.45f,.85f));
    }
};
} // namespace game_entry::CatchBar
