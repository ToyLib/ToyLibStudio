#pragma once

#include "Engine/Core/Application.h"
#include "Utils/MathUtil.h"
#include <array>
#include <ctime>

namespace toy {
class MeshComponent;
class ParticleComponent;
class SkeletalMeshComponent;
class SpriteComponent;
}

namespace game_entry::CoolClock
{
inline constexpr char DisplayName[] = "Cool Clock";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr bool VulkanOnly = true;
inline constexpr int ListPriority = 10;

class Application final : public toy::Application
{
    const char* GetGameWindowTitle() const override { return DisplayName; }
    void InitGame() override;
    void UpdateGame(float dt) override;
    void CreateDigits();
    void SetPeriod(int hour);
    void Tick(const std::tm& time);
    Vector3 Project(Vector3 point);

    template<class T = toy::MeshComponent>
    toy::Actor* Model(const char* file, Vector3 position, float scale);

    toy::Actor *hour{}, *minute{}, *second{}, *cat{};
    toy::SkeletalMeshComponent* runner{};
    toy::SpriteComponent* forest{};
    std::array<toy::SpriteComponent*, 18> digits{};
    toy::ParticleComponent* smoke{};
    const Vector3 start{80, -100, -600}, end{49, -100, 0};
    float runTime = 10.f;
    int period = -1;
    std::time_t lastTick = -1;
};
} // namespace game_entry::CoolClock
