#pragma once
#include "ToyGen/ToyGen.h"
#include "Starlight.h"
#include "GpuCosmos.h"

namespace firstlight {

// 星のシミュレーションと描画を結び、入力に応じて観測視点を更新する。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "First Light  /  Galaxy Formation"; }
    void InitGame() override;
    void ShutdownGame() override
    {
#if TOY_ENABLE_OPENGL
        glLight.reset();
#endif
        frame.reset();
    }
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float deltaTime) override;

private:
    void restart();
    void draw();
    void updateHud();
    void setMode(bool gpuDraw, bool gpuMode);
    Cosmos cosmos;
    std::shared_ptr<uint32_t> visibleStars;
    std::optional<GpuCosmos> gpu;
    bool gpuEnabled=false;
    bool simulatingOnGpu() const { return gpuRendering && gpuEnabled; }
    std::unique_ptr<Starlight> light;
#if TOY_ENABLE_OPENGL
    std::shared_ptr<class GLStarlight> glLight;
#endif
    toy::SpriteComponent* screen{};
    bool gpuRendering=true;
    toygen::FixedStepper stepper{Cosmos::Step, 5};
    std::optional<toygen::OrbitCamera> camera;
    std::optional<toygen::HudText> title, phase, telemetry, particles, controls;
    std::shared_ptr<toy::Texture> frame;
    unsigned seed=42;
    int speed=1;
    bool paused=false, autoOrbit=true, showHud=true, arms=true, dirty=true;
};

} // namespace firstlight

namespace game_entry::FirstLight {
using Application = firstlight::Game;
inline constexpr char DisplayName[] = "First Light";
inline constexpr int ListPriority = 10;
inline constexpr int VirtualWidth = firstlight::Starlight::W;
inline constexpr int VirtualHeight = firstlight::Starlight::H;
}
