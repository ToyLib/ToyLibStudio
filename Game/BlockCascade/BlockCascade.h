#pragma once

#include "Board.h"
#include "ToyGen/Canvas2D.h"

#include <optional>

namespace blockcascade {

// 盤面の落下と入力を進め、操作中のブロックと確定済みのマスを描き分ける。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "Block Cascade"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float seconds) override;

private:
    void Refresh();

    Board mBoard{std::random_device{}()};
    std::optional<toygen::CellGrid2D> mCells;
    std::optional<toygen::CellGrid2D> mPreview;
    std::optional<toygen::HudText> mStats;
    std::optional<toygen::HudText> mState;
    toygen::KeyRepeat mLeft;
    toygen::KeyRepeat mRight;
    toygen::KeyRepeat mDown;
    float mFrameSeconds = 0.0f;
    bool mPaused = false;
};

} // namespace blockcascade
