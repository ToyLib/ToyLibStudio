#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>

namespace langtonsant {

struct Cell
{
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t z = 0;
    bool operator==(const Cell&) const = default;

    Cell operator-() const { return {-x, -y, -z}; }
    Cell operator+(Cell other) const { return {x + other.x, y + other.y, z + other.z}; }
};

struct CellHash
{
    std::size_t operator()(Cell cell) const
    {
        const std::hash<std::int64_t> hash;
        const auto combine = [](std::size_t seed, std::size_t value)
        {
            return seed ^ (value + 0x9e3779b9u + (seed << 6) + (seed >> 2));
        };
        return combine(combine(hash(cell.x), hash(cell.y)), hash(cell.z));
    }
};

enum class Turn { Right, PitchUp, PitchDown, Left, CycleAxes };
enum class Mode { Standard, Highway, Planar };

// マスの色に従ってアリの向きを変え、色の反転と移動を一手ずつ処理する。
class Simulation
{
public:
    explicit Simulation(Mode mode = Mode::Standard) : mMode(mode) {}

    Mode GetMode() const { return mMode; }
    bool IsPlanar() const { return mMode == Mode::Planar; }
    std::size_t StateCount() const { return Rules().size(); }
    Turn NextTurn() const { return Rules()[StateAt(mPosition)]; }

    Turn Step()
    {
        const auto cell = mCells.try_emplace(mPosition, 0).first;
        const auto rules = Rules();
        const auto turn = rules[cell->second];
        if (++cell->second == rules.size())
        {
            mCells.erase(cell);
        }

        const auto forward = mForward;
        switch (turn)
        {
        case Turn::Right:     mForward = mRight; mRight = -forward; break;
        case Turn::PitchUp:   mForward = mUp;    mUp = -forward;    break;
        case Turn::PitchDown: mForward = -mUp;   mUp = forward;     break;
        case Turn::Left:      mForward = -mRight; mRight = forward;  break;
        case Turn::CycleAxes: mForward = mRight; mRight = mUp; mUp = forward; break;
        }
        mPosition = mPosition + mForward;
        ++mSteps;
        return turn;
    }

    Cell Position() const { return mPosition; }
    std::uint64_t Steps() const { return mSteps; }
    const auto& PaintedCells() const { return mCells; }
    std::size_t StateAt(Cell cell) const
    {
        const auto found = mCells.find(cell);
        return found == mCells.end() ? 0 : found->second;
    }

private:
    std::span<const Turn> Rules() const
    {
        static constexpr std::array standard{Turn::Right, Turn::PitchUp, Turn::PitchDown, Turn::Left};
        static constexpr std::array highway{Turn::Right, Turn::PitchUp, Turn::PitchUp, Turn::CycleAxes};
        static constexpr std::array planar{Turn::Right, Turn::Left};
        switch (mMode)
        {
        case Mode::Highway: return highway;
        case Mode::Planar:  return planar;
        default:            return standard;
        }
    }

    Mode mMode;
    std::unordered_map<Cell, std::size_t, CellHash> mCells;
    Cell mPosition;
    Cell mForward{0, 0, 1};
    Cell mUp{0, 1, 0};
    Cell mRight{1, 0, 0};
    std::uint64_t mSteps = 0;
};

} // namespace langtonsant
