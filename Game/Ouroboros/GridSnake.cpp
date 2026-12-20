#include "GridSnake.h"
#include "Ring.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ouroboros {
namespace {

constexpr float GridRingRadius = 12.0f;
constexpr double FadeSeconds = 1.5;
constexpr double GrowEnd = 11.0;
constexpr double HeadSpeed = 8.0;      // cells per second
constexpr double AntStart = 11.0;
constexpr double AntRate = 30.0;       // steps = AntRate * (t - AntStart)^2
const Vector3 AntColor{0.07f, 0.20f, 0.26f};

} // namespace

void GridSnake::Init(toy::Application& app)
{
    toygen::Canvas2D canvas(app);
    const Vector2 size = canvas.Size();
    const float pitch = std::floor(std::min(size.x / Columns, size.y / Rows));
    const Vector2 origin{(size.x - pitch * Columns) * 0.5f, (size.y - pitch * Rows) * 0.5f};
    mGrid.emplace(canvas.AddCellGrid(origin, Columns, Rows, pitch - 1.0f, 1.0f, 5));
    mFade.emplace(canvas.Fill(Vector2::Zero, size, Vector3{0.004f, 0.004f, 0.012f}, 50));
    mFade->SetOpacity(1.0f);

    // Rasterize a circle in travel order, dropping repeated cells.
    const int samples = static_cast<int>(GridRingRadius * 16);
    for (int i = 0; i < samples; ++i)
    {
        const float angle = 2.0f * std::numbers::pi_v<float> * i / samples;
        const Cell cell{Columns / 2 + static_cast<int>(std::lround(GridRingRadius * std::cos(angle))),
                        Rows / 2 + static_cast<int>(std::lround(GridRingRadius * std::sin(angle)))};
        if (mRing.empty() || mRing.back().column != cell.column || mRing.back().row != cell.row)
        {
            mRing.push_back(cell);
        }
    }
    if (mRing.size() > 1 && mRing.front().column == mRing.back().column &&
        mRing.front().row == mRing.back().row)
    {
        mRing.pop_back();
    }
    ResetAnt();
}

void GridSnake::ResetAnt()
{
    mAnt.assign(static_cast<std::size_t>(Columns) * Rows, 0);
    mAntColumn = Columns / 2;
    mAntRow = Rows / 2;
    mAntDirection = 0;
    mAntSteps = 0;
    for (int row = 0; row < Rows; ++row)
    {
        for (int column = 0; column < Columns; ++column)
        {
            mGrid->Clear(column, row);
        }
    }
    mDrawn.clear();
}

void GridSnake::StepAnt()
{
    auto& cell = mAnt[static_cast<std::size_t>(mAntRow) * Columns + mAntColumn];
    mAntDirection = (mAntDirection + (cell ? 3 : 1)) % 4;  // black: turn right, white: turn left
    cell ^= 1;
    if (cell)
    {
        mGrid->Set(mAntColumn, mAntRow, AntColor);
    }
    else
    {
        mGrid->Clear(mAntColumn, mAntRow);
    }
    constexpr int dx[]{0, 1, 0, -1};
    constexpr int dy[]{-1, 0, 1, 0};
    mAntColumn = (mAntColumn + dx[mAntDirection] + Columns) % Columns;
    mAntRow = (mAntRow + dy[mAntDirection] + Rows) % Rows;
    ++mAntSteps;
}

void GridSnake::DrawSnake(double t)
{
    // Restore what the snake covered last frame.
    for (const auto& cell : mDrawn)
    {
        if (mAnt[static_cast<std::size_t>(cell.row) * Columns + cell.column])
        {
            mGrid->Set(cell.column, cell.row, AntColor);
        }
        else
        {
            mGrid->Clear(cell.column, cell.row);
        }
    }
    mDrawn.clear();

    const int ringSize = static_cast<int>(mRing.size());
    const long head = static_cast<long>(HeadSpeed * t);
    const double grown = std::clamp(t / GrowEnd, 0.0, 1.0);
    const double smooth = grown * grown * (3.0 - 2.0 * grown);
    const int length = std::clamp(1 + static_cast<int>(smooth * (ringSize - 1)), 1, ringSize);
    for (int i = 0; i < length; ++i)
    {
        const long index = ((head - (length - 1 - i)) % ringSize + ringSize) % ringSize;
        const Cell cell = mRing[static_cast<std::size_t>(index)];
        const float s = length > 1 ? static_cast<float>(i) / (length - 1) : 1.0f;
        mGrid->Set(cell.column, cell.row, Tint(s));
        mDrawn.push_back(cell);
    }
}

void GridSnake::Update(double t)
{
    mVisible = true;
    mFade->SetVisible(true);
    const long target = t > AntStart
        ? static_cast<long>(AntRate * (t - AntStart) * (t - AntStart)) : 0;
    if (target < mAntSteps)
    {
        ResetAnt();
    }
    while (mAntSteps < target)
    {
        StepAnt();
    }
    DrawSnake(t);

    const double fadeIn = std::clamp(t / FadeSeconds, 0.0, 1.0);
    const double fadeOut = std::clamp((Seconds - t) / FadeSeconds, 0.0, 1.0);
    mFade->SetOpacity(static_cast<float>(1.0 - std::min(fadeIn, fadeOut)));
}

void GridSnake::Hide()
{
    if (!mVisible)
    {
        return;
    }
    mVisible = false;
    ResetAnt();
    mFade->SetVisible(false);
}

} // namespace ouroboros
