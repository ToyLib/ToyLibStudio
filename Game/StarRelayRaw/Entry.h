#pragma once
#include "Utils/MathUtil.h"
#include "Engine/Core/Application.h"
#include "Round.h"
#include <array>
#include <vector>

namespace toy {
class Actor;
class ChoiceListActor;
class GravityComponent;
class SoundComponent;
class UnlitMeshComponent;
class DirMoveComponent;
class SkeletalMeshComponent;
class TextSpriteComponent;
class SpriteComponent;
}

namespace game_entry::StarRelayRaw {
inline constexpr char DisplayName[] = "Star Relay (ToyLib)";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

class Application final : public toy::Application
{
    const char* GetGameWindowTitle() const override { return DisplayName; }
    void InitGame() override;
    void ProcessInput(const toy::InputState&) override;
    void ProcessCapturedInput(const toy::InputState& input) override;
    void UpdateGame(float dt) override;
    friend struct GameplaySmoke;
    void Reset();
    void TogglePause();
    void CreateBoundary();
    struct Section { toy::UnlitMeshComponent* mesh; Vector3 start, end; };
    std::vector<Section> boundary;
    void MoveSpikes();
    void CreateHUD();
    void RefreshHUD();
    void UpdateRound(float dt);
    bool CanDeliver() const;
    Vector3 Ground(float x, float z, float height = 0) const;

    Round round;
    toy::ChoiceListActor *pauseMenu{}, *clearMenu{}, *timeoutMenu{};
    toy::GravityComponent* gravity = nullptr;
    toy::SoundComponent* footsteps = nullptr;
    Vector3 previousPosition = Vector3::Zero;
    toy::Actor *hero = nullptr, *master = nullptr, *heroLabel = nullptr;
    toy::DirMoveComponent* move = nullptr;
    toy::SkeletalMeshComponent* model = nullptr;
    int motion = -1;
    std::array<toy::Actor*, Round::StarCount> stars{};
    std::array<toy::Actor*, 3> spikes{};
    toy::TextSpriteComponent *score{}, *goal{}, *charge{}, *hint{};
    toy::SpriteComponent *bar{};
};
}
