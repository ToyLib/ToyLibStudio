#pragma once

#include <algorithm>
#include <cmath>

namespace toy::kit {

// 秒単位。移動やボタンなど、開始とクリアの条件はゲーム側で決める。
class TimedRound
{
public:
    enum class State { Ready, Playing, Cleared, TimedOut };

    explicit TimedRound(float limit)
        : mLimit(std::isfinite(limit) && limit > 0 ? limit : 0) {}

    State Status() const { return mState; }
    bool Playing() const { return mState == State::Playing; }
    bool Finished() const { return mState == State::Cleared || mState == State::TimedOut; }
    // Elapsed は演出用の経過時間、ScoreTime はペナルティ込みの記録。Remaining は後者を使う。
    double Elapsed() const { return mElapsed; }
    double ScoreTime() const { return mElapsed + mPenalty; }
    double Remaining() const { return std::max(0.0, mLimit - ScoreTime()); }

    // Ready のときだけ開始する。移動中に毎フレーム呼んでも計時はやり直さない。
    void Start()
    {
        if (mState == State::Ready)
        {
            mState = mLimit > 0 ? State::Playing : State::TimedOut;
        }
    }
    void Update(float dt) { Advance(mElapsed, dt); }
    void Penalize(float seconds) { Advance(mPenalty, seconds); }
    // Update / Penalize で残り時間がゼロになった時点で時間切れが確定する。
    // 同じフレームで Clear を呼んでも結果は変わらない。再利用する場合は Reset してから Start する。
    void Clear()
    {
        if (Playing())
        {
            mState = State::Cleared;
        }
    }
    void Reset()
    {
        mElapsed = mPenalty = 0;
        mState = State::Ready;
    }

private:
    void Advance(double& counter, float seconds)
    {
        if (!Playing() || !std::isfinite(seconds) || seconds <= 0)
        {
            return;
        }
        counter += seconds;
        if (Remaining() == 0)
        {
            mState = State::TimedOut;
        }
    }
    State mState = State::Ready;
    double mLimit, mElapsed = 0, mPenalty = 0;
};

} // namespace toy::kit
