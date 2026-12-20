#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>

namespace blockcascade {

struct Cell
{
    int x;
    int y;
};

using Shape = std::array<Cell, 4>;

enum ShapeIndex { Straight, Square, Tee, Jay, Ell, Ess, Zee };

inline constexpr std::array Shapes{
    Shape{Cell{-1, 0}, {0, 0}, {1, 0}, {2, 0}},   // I
    Shape{Cell{0, -1}, {1, -1}, {0, 0}, {1, 0}},  // O
    Shape{Cell{0, -1}, {-1, 0}, {0, 0}, {1, 0}},  // T
    Shape{Cell{-1, -1}, {-1, 0}, {0, 0}, {1, 0}}, // J
    Shape{Cell{1, -1}, {-1, 0}, {0, 0}, {1, 0}},  // L
    Shape{Cell{0, -1}, {1, -1}, {-1, 0}, {0, 0}}, // S
    Shape{Cell{-1, -1}, {0, -1}, {0, 0}, {1, 0}}, // Z
};
inline constexpr int BlocksPerPiece = static_cast<int>(Shape{}.size());

struct Piece
{
    int shape;
    int turn;
    Cell position;
};

inline Cell Block(const Piece& piece, int index)
{
    auto cell = Shapes[piece.shape][index];
    if (piece.shape != Square)
    {
        // The straight piece pivots between cells, keeping both rotations in its spawn area.
        const int pivotOffset = piece.shape == Straight ? 1 : 0;
        for (int i = 0; i < piece.turn; ++i)
        {
            cell = {pivotOffset - cell.y, cell.x};
        }
    }
    return {cell.x + piece.position.x, cell.y + piece.position.y};
}

// ブロックを置ける位置を判定し、固定後に揃った行を取り除く。
class Board
{
public:
    static constexpr int Width = 10;
    static constexpr int Height = 20;
    using Row = std::array<int, Width>;
    using Grid = std::array<Row, Height>;

    explicit Board(std::uint32_t seed) : mRandom(seed) { Reset(); }

    void Reset()
    {
        mGrid = {};
        mScore = mLines = 0;
        mUsed = Shapes.size();
        mNext = Draw();
        Spawn();
    }

    const Grid& Cells() const { return mGrid; }
    Piece Active() const { return mPiece; }
    int Next() const { return mNext; }
    std::uint64_t Lines() const { return mLines; }
    std::uint64_t Score() const { return mScore; }
    bool Finished() const { return mFinished; }
    std::uint64_t Level() const { return 1 + mLines / LinesPerLevel; }
    float FallInterval() const
    {
        return std::max(0.10f, std::pow(0.86f, static_cast<float>(Level() - 1)));
    }

    bool Grounded() const { return !mFinished && !Fits(Below(mPiece)); }

    bool Move(int direction)
    {
        auto piece = mPiece;
        piece.position.x += direction;
        return Adjust(piece);
    }

    bool Rotate(int direction)
    {
        if (mFinished || mPiece.shape == Square)
        {
            return false;
        }

        auto piece = mPiece;
        piece.turn = (piece.turn + direction + 4) % 4;
        const int riseLimit = Grounded() ? 2 : 0;
        for (int rise = 0; rise <= riseLimit; ++rise)
        {
            piece.position.y = mPiece.position.y - rise;
            for (int offset : {0, -1, 1, -2, 2})
            {
                piece.position.x = mPiece.position.x + offset;
                if (Adjust(piece))
                {
                    return true;
                }
            }
        }
        return false;
    }

    Piece Landing() const
    {
        auto piece = mPiece;
        if (mFinished)
        {
            return piece;
        }
        auto next = piece;
        ++next.position.y;
        while (Fits(next))
        {
            piece = next;
            ++next.position.y;
        }
        return piece;
    }

    void Drop()
    {
        if (!mFinished)
        {
            mPiece = Landing();
            Lock();
        }
    }

    void SoftDrop()
    {
        const auto next = Below(mPiece);
        if (!mFinished && Fits(next))
        {
            mPiece = next;
            mFallElapsed = 0.0f;
        }
    }

    void Advance(float seconds)
    {
        if (mFinished || seconds <= 0.0f)
        {
            return;
        }

        if (Grounded())
        {
            mLockElapsed += seconds;
            if (mLockElapsed >= LockDelay)
            {
                Lock();
            }
            return;
        }

        const float interval = FallInterval();
        mFallElapsed += seconds;
        if (mFallElapsed >= interval)
        {
            mFallElapsed -= interval;
            mPiece = Below(mPiece);
        }
    }

private:
    static constexpr std::uint64_t LinesPerLevel = 8;
    static constexpr float LockDelay = 0.55f;
    static constexpr int MaxLockResets = 8;

    static Piece Below(Piece piece)
    {
        ++piece.position.y;
        return piece;
    }

    bool Fits(const Piece& piece) const
    {
        for (int index = 0; index < BlocksPerPiece; ++index)
        {
            const auto [x, y] = Block(piece, index);
            if (x < 0 || x >= Width || y < 0 || y >= Height || mGrid[y][x] != 0)
            {
                return false;
            }
        }
        return true;
    }

    bool Adjust(Piece piece)
    {
        if (mFinished || !Fits(piece))
        {
            return false;
        }
        if (Grounded() && mLockResets < MaxLockResets)
        {
            mLockElapsed = 0.0f;
            ++mLockResets;
        }
        mPiece = piece;
        return true;
    }

    int Draw()
    {
        if (mUsed == mBag.size())
        {
            for (std::size_t i = 0; i < mBag.size(); ++i)
            {
                mBag[i] = static_cast<int>(i);
            }
            std::shuffle(mBag.begin(), mBag.end(), mRandom);
            mUsed = 0;
        }
        return mBag[mUsed++];
    }

    void Spawn()
    {
        mPiece = {mNext, 0, {Width / 2, 1}};
        mNext = Draw();
        mFallElapsed = mLockElapsed = 0.0f;
        mLockResets = 0;
        mFinished = !Fits(mPiece);
    }

    void Lock()
    {
        for (int index = 0; index < BlocksPerPiece; ++index)
        {
            const auto [x, y] = Block(mPiece, index);
            mGrid[y][x] = mPiece.shape + 1;
        }

        std::array<bool, Width> fullColumns;
        fullColumns.fill(true);
        for (const auto& row : mGrid)
        {
            for (int x = 0; x < Width; ++x)
            {
                fullColumns[x] = fullColumns[x] && row[x] != 0;
            }
        }

        Grid compacted{};
        int write = Height - 1;
        for (int y = Height - 1; y >= 0; --y)
        {
            const auto& row = mGrid[y];
            if (std::all_of(row.begin(), row.end(), [](int cell) { return cell != 0; }))
            {
                continue;
            }
            for (int x = 0; x < Width; ++x)
            {
                compacted[write][x] = fullColumns[x] ? 0 : row[x];
            }
            --write;
        }
        mGrid = compacted;
        const int cleared = write + 1 +
            static_cast<int>(std::count(fullColumns.begin(), fullColumns.end(), true));
        mLines += cleared;
        mScore += 5 + 100 * cleared * cleared;
        Spawn();
    }

    std::mt19937 mRandom;
    Grid mGrid{};
    std::array<int, Shapes.size()> mBag{};
    std::size_t mUsed = Shapes.size();
    Piece mPiece{};
    int mNext = 0;
    std::uint64_t mLines = 0;
    std::uint64_t mScore = 0;
    float mFallElapsed = 0.0f;
    float mLockElapsed = 0.0f;
    int mLockResets = 0;
    bool mFinished = false;
};

} // namespace blockcascade
