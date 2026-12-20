#pragma once

#include "Board.h"
#include "ToyGen/Canvas2D.h"

#include <array>
#include <optional>

namespace toy {
class TextSpriteComponent;
}

namespace minesweeper {

// プレイヤーの操作を盤面のマスに対応付け、開示結果を表示する。
class Game final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "Minesweeper"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGame(float seconds) override;

private:
    struct Tile
    {
        toy::SpriteComponent* highlight;
        toy::SpriteComponent* face;
        toy::TextSpriteComponent* glyph;
        toy::SpriteComponent* icon;
    };

    void Reset(int difficulty);
    void BuildTiles();
    void Refresh();
    void RefreshTimer();
    std::optional<int> TileAt(Vector2 pointer) const;

    Board mBoard{std::random_device{}()};
    toy::Actor* mTileActor = nullptr;
    std::vector<Tile> mTiles;
    toygen::PixelArt mFlagIcon;
    toygen::PixelArt mMineIcon;
    std::vector<toygen::Rectangle> mLevelButtons;
    std::optional<toygen::HudText> mCounter;
    std::optional<toygen::HudText> mTimer;
    std::optional<toygen::HudText> mStatus;
    Vector2 mOrigin{};
    toygen::Grid2D mGrid{};
    float mPitch = 24.0f;
    float mSeconds = 0.0f;
    int mDifficulty = 0;
    int mShownSeconds = -1;
};

} // namespace minesweeper
