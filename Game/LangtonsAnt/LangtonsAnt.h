#pragma once

#include "Simulation.h"
#include "ToyGen/ToyGen.h"

#include <vector>

namespace langtonsant {

// アリの移動を進めながら、盤面の変化を画面に反映する。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "Langton's Ant"; }
    void InitGame() override;
    void ShutdownGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float seconds) override;

private:
    struct AntPart
    {
        toygen::ObjectVisual visual;
        Vector3 offset;
        float yaw = 0.0f;
    };

    void Advance();
    void ResetSimulation(Mode mode);
    void SetViewCenter(Cell center);
    void RefreshVolume();
    void RefreshHud();

    Simulation mSimulation;
    Mode mSpatialMode = Mode::Standard;
    std::optional<toygen::OrbitCamera> mCamera;
    std::optional<toygen::HudText> mStatus;
    std::optional<toygen::HudText> mRule;
    static constexpr std::size_t TrailLength = 72;
    std::optional<toygen::Lines> mGuide;
    std::optional<toygen::Lines> mCursor;
    bool mShowGuide = true;
    std::array<toygen::ObjectVisual, TrailLength> mTrail{};
    std::array<Cell, TrailLength> mTrailStarts{};
    std::vector<AntPart> mAnt;
    std::shared_ptr<toy::VertexArray> mTileMesh;
    std::array<std::vector<toygen::ObjectVisual>, 3> mTiles;
    Cell mViewCenter;
    Vector3 mDisplayPosition;
    Quaternion mRotation;
    Quaternion mDisplayRotation;
    double mStepBudget = 0.0;
    std::size_t mSpeed = 1;
    bool mPaused = false;
};

} // namespace langtonsant
