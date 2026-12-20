#pragma once

#include <algorithm>
#include <random>
#include <vector>

namespace minesweeper {

struct Level
{
    int columns;
    int rows;
    int mines;
};

inline constexpr Level Levels[]{{9, 9, 10}, {16, 16, 40}, {30, 16, 99}};

enum class Phase { Ready, Playing, Won, Lost };

struct Cell
{
    bool mine = false;
    bool open = false;
    bool flagged = false;
    int neighbors = 0;
};

// 地雷の配置、周囲の地雷数、開いたマスと旗の状態を管理する。
class Board
{
public:
    explicit Board(unsigned seed) : mRandom(seed) { Reset(Levels[0]); }

    void Reset(Level level)
    {
        mLevel = level;
        mCells.assign(level.columns * level.rows, {});
        mPhase = Phase::Ready;
        mFlags = 0;
        mOpened = 0;
        mHit = -1;
    }

    const std::vector<Cell>& Cells() const { return mCells; }
    Phase Status() const { return mPhase; }
    int Remaining() const { return mLevel.mines - mFlags; }
    int Hit() const { return mHit; }

    void Flag(int index)
    {
        auto& cell = mCells[index];
        if (Finished() || cell.open)
        {
            return;
        }
        cell.flagged = !cell.flagged;
        mFlags += cell.flagged ? 1 : -1;
    }

    void Open(int index)
    {
        const auto& cell = mCells[index];
        if (Finished() || cell.flagged)
        {
            return;
        }
        if (mPhase == Phase::Ready)
        {
            PlantMines(index);
            mPhase = Phase::Playing;
        }
        if (cell.open)
        {
            Chord(index);
        }
        else
        {
            Reveal(index);
        }
        if (mPhase == Phase::Playing &&
            mOpened == static_cast<int>(mCells.size()) - mLevel.mines)
        {
            mPhase = Phase::Won;
            for (auto& candidate : mCells)
            {
                candidate.flagged = candidate.mine;
            }
            mFlags = mLevel.mines;
        }
    }

private:
    bool Finished() const { return mPhase == Phase::Lost || mPhase == Phase::Won; }

    template<typename Function>
    void ForNeighbors(int index, Function visit) const
    {
        const int column = index % mLevel.columns;
        const int row = index / mLevel.columns;
        for (int y = std::max(0, row - 1); y <= std::min(mLevel.rows - 1, row + 1); ++y)
        {
            for (int x = std::max(0, column - 1); x <= std::min(mLevel.columns - 1, column + 1); ++x)
            {
                const int neighbor = y * mLevel.columns + x;
                if (neighbor != index)
                {
                    visit(neighbor);
                }
            }
        }
    }

    void PlantMines(int first)
    {
        std::vector<bool> safe(mCells.size());
        safe[first] = true;
        ForNeighbors(first, [&](int index) { safe[index] = true; });
        std::vector<int> candidates;
        for (int index = 0; index < static_cast<int>(mCells.size()); ++index)
        {
            if (!safe[index])
            {
                candidates.push_back(index);
            }
        }
        std::shuffle(candidates.begin(), candidates.end(), mRandom);
        for (int i = 0; i < mLevel.mines; ++i)
        {
            const int index = candidates[i];
            mCells[index].mine = true;
            ForNeighbors(index, [&](int neighbor) { ++mCells[neighbor].neighbors; });
        }
    }

    void Reveal(int index)
    {
        auto& cell = mCells[index];
        if (cell.open || cell.flagged || Finished())
        {
            return;
        }
        cell.open = true;
        if (cell.mine)
        {
            mHit = index;
            mPhase = Phase::Lost;
            return;
        }
        ++mOpened;
        if (cell.neighbors == 0)
        {
            ForNeighbors(index, [&](int neighbor) { Reveal(neighbor); });
        }
    }

    void Chord(int index)
    {
        int flags = 0;
        ForNeighbors(index, [&](int neighbor) { flags += mCells[neighbor].flagged; });
        if (flags == mCells[index].neighbors)
        {
            ForNeighbors(index, [&](int neighbor) { Reveal(neighbor); });
        }
    }

    std::mt19937 mRandom;
    Level mLevel{};
    std::vector<Cell> mCells;
    Phase mPhase = Phase::Ready;
    int mFlags = 0;
    int mOpened = 0;
    int mHit = -1;
};

} // namespace minesweeper
