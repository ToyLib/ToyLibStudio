#pragma once

#include "FermatMath.h"

#include <vector>

namespace fermat {

enum class SearchStatus { Running, Paused, LimitReached };

struct SearchSnapshot
{
    unsigned exponent = math::MinExponent;
    SearchStatus status = SearchStatus::Running;
    std::uint64_t completedRange = 0; // 探索を完了した b の最大値。
    std::uint64_t completedInRow = 0; // 次の b に対して確認を終えた a の個数。
    std::uint64_t tested = 0; // 評価した (a, b, c) の総数。
    std::uint64_t exact = 0;
    std::uint64_t testsPerSecond = 0;
    std::optional<FermatPoint> closest; // 完全一致を除き、曲面との高さの差が最小の点。
};

// 指数ごとに整数の組を順に調べ、フレームをまたいで探索位置と最良の近似を保持する。
class SearchEngine
{
public:
    explicit SearchEngine(unsigned exponent = math::MinExponent);
    void Reset(unsigned exponent);
    void TogglePause();
    // 最大 pairBudget 組の (a, b) を調べ、途中の行から再開できるように進捗を残す。
    void Advance(std::uint64_t pairBudget);
    const SearchSnapshot& GetSnapshot() const { return mSnapshot; }
    std::vector<FermatPoint> TakeDiscoveries();

private:
    void RecordDiscovery(const FermatPoint& point);

    SearchSnapshot mSnapshot;
    std::vector<FermatPoint> mDiscoveries;
    std::uint64_t mLimit = 0;
};

} // namespace fermat
