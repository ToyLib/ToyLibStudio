#pragma once

#include "ToyGen/ToyGen.h"
#include "Asset/AssetManager.h"
#include "Input/InputSystem.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Render/IRenderer.h"

#include <cmath>
#include <optional>
#include <vector>

namespace toygen {

struct GridCell
{
    int column;
    int row;
};

struct Grid2D
{
    Vector2 origin;
    Vector2 pitch;

    Vector2 Cell(int column, int row) const
    {
        return Vector2{origin.x + pitch.x * column, origin.y + pitch.y * row};
    }

    std::optional<GridCell> CellAt(Vector2 point, int columns, int rows) const
    {
        if (pitch.x <= 0.0f || pitch.y <= 0.0f ||
            !std::isfinite(pitch.x) || !std::isfinite(pitch.y))
        {
            return std::nullopt;
        }
        const double column = (static_cast<double>(point.x) - origin.x) / pitch.x;
        const double row = (static_cast<double>(point.y) - origin.y) / pitch.y;
        if (column >= 0.0 && column < columns && row >= 0.0 && row < rows)
        {
            return GridCell{static_cast<int>(column), static_cast<int>(row)};
        }
        return std::nullopt;
    }
};

// A scene-owned rectangle in virtual UI coordinates, measured from the top left.
class Rectangle
{
public:
    void SetColor(const Vector3& color) { mSprite->SetColor(color); }
    void SetVisible(bool visible) { mSprite->SetVisible(visible); }
    void SetOpacity(float opacity) { mSprite->SetAlpha(opacity); }

private:
    friend class Canvas2D;
    explicit Rectangle(toy::SpriteComponent& sprite) : mSprite(&sprite) {}
    toy::SpriteComponent* mSprite;
};

// A scene-owned block of colored cells. Cells start empty; empty cells show what is behind.
class CellGrid2D
{
public:
    CellGrid2D(const CellGrid2D&) = delete;
    CellGrid2D& operator=(const CellGrid2D&) = delete;
    CellGrid2D(CellGrid2D&&) = default;
    CellGrid2D& operator=(CellGrid2D&&) = default;

    // Unchanged cells cost only a comparison. Cells outside the grid are ignored.
    void Set(int column, int row, const Vector3& color) { Update(column, row, color); }
    void Clear(int column, int row) { Update(column, row, std::nullopt); }

private:
    friend class Canvas2D;
    struct Cell
    {
        Rectangle rectangle;
        std::optional<Vector3> color;
    };

    CellGrid2D(int columns, int rows) : mColumns(columns), mRows(rows) {}

    void Update(int column, int row, const std::optional<Vector3>& color)
    {
        if (column < 0 || column >= mColumns || row < 0 || row >= mRows)
        {
            return;
        }
        auto& cell = mCells[static_cast<std::size_t>(row) * mColumns + column];
        if (cell.color == color)
        {
            return;
        }
        cell.color = color;
        cell.rectangle.SetVisible(color.has_value());
        if (color)
        {
            cell.rectangle.SetColor(*color);
        }
    }

    int mColumns;
    int mRows;
    std::vector<Cell> mCells;
};

// 画面上の座標で図形を組み立てるための 2D 描画窓口。
class Canvas2D
{
public:
    explicit Canvas2D(toy::Application& app)
        : mActor(app.GetActorManager()->Create<toy::Actor>()),
          mWhite(app.GetAssetManager()->GetWhite1x1Texture())
    {
    }

    Vector2 Size() const
    {
        const auto* renderer = mActor->GetApp()->GetRenderer();
        return Vector2{renderer->GetVirtualWidth(), renderer->GetVirtualHeight()};
    }

    Rectangle Fill(const Vector2& position, const Vector2& size, const Vector3& color,
                   int order = 0)
    {
        auto* sprite = mActor->CreateComponent<toy::SpriteComponent>(order);
        sprite->SetTexture(mWhite);
        sprite->SetIsTopLeft(true);
        sprite->SetOffset(Vector3{position.x, position.y, 0.0f});
        sprite->SetScale(size.x, size.y);
        sprite->SetColor(color);
        return Rectangle(*sprite);
    }

    // Square cells of cellSize, separated by gap. position is the first cell's top left.
    CellGrid2D AddCellGrid(const Vector2& position, int columns, int rows, float cellSize,
                           float gap = 0.0f, int order = 0)
    {
        CellGrid2D cells(std::max(0, columns), std::max(0, rows));
        const Grid2D grid{position, Vector2{cellSize + gap, cellSize + gap}};
        cells.mCells.reserve(static_cast<std::size_t>(cells.mColumns) * cells.mRows);
        for (int row = 0; row < cells.mRows; ++row)
        {
            for (int column = 0; column < cells.mColumns; ++column)
            {
                auto rectangle = Fill(grid.Cell(column, row), Vector2{cellSize, cellSize},
                                      Vector3::Zero, order);
                rectangle.SetVisible(false);
                cells.mCells.push_back({rectangle, std::nullopt});
            }
        }
        return cells;
    }

private:
    toy::Actor* mActor;
    std::shared_ptr<toy::Texture> mWhite;
};

// Use once per input frame and once per key. Emits at most one repeat per frame.
class KeyRepeat
{
public:
    bool Step(const toy::InputState& input, toy::Key key, float seconds)
    {
        const auto state = input.Keyboard.State(key);
        if (state == toy::ButtonState::Pressed)
        {
            mRemaining = Delay;
            return true;
        }
        if (state != toy::ButtonState::Held)
        {
            Reset();
            return false;
        }
        mRemaining -= std::max(0.0f, seconds);
        if (mRemaining > 0.0f)
        {
            return false;
        }
        mRemaining = Interval;
        return true;
    }

    void Reset() { mRemaining = Delay; }

private:
    static constexpr float Delay = 0.16f;
    static constexpr float Interval = 0.055f;
    float mRemaining = Delay;
};

} // namespace toygen
