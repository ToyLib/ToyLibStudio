#pragma once
#include <algorithm>
#include <cmath>

namespace game_entry::StarRelayRaw {

// ゲームのルールを試すときはここから始めましょう。描画や入力がなくても、
// Start → Tick → Hit のように呼ぶだけで残り時間の変化を確認できます。
struct Round
{
    enum class State { Ready, Playing, Clear, Timeout };
    State state = State::Ready;
    double elapsed = 0;
    int penalty = 0;
    float cooldown = 0;   // 次に磁石を使えるまでの秒数
    float pulse = 0;      // 磁石と無敵の残り秒数
    float protection = 0; // トゲに触れた直後の無敵時間
    static constexpr double TimeLimit = 25.0;
    static constexpr float PulseCooldownSec = 5.f;
    static constexpr float PulseDurationSec = 1.5f;
    static constexpr float HitProtectionSec = 1.3f;
    static constexpr int StarCount = 8;
    int collected = 0;

    bool AllStarsCollected() const { return collected == StarCount; }

    bool CanDeliver(bool nearMaster) const
    {
        return state == State::Playing && AllStarsCollected() && nearMaster;
    }

    // トゲに触れると記録に 3 秒を足します。実際の経過時間を分けておくと、トゲの動きは飛びません。
    double Score() const { return elapsed + penalty; }
    double Remaining() const { return std::max(0., TimeLimit - Score()); }
    bool Finished() const { return state == State::Clear || state == State::Timeout; }
    void Start()
    {
        if (state == State::Ready)
        {
            state = State::Playing;
        }
    }

    // 磁石の効果が切れても、再使用までのカウントはまだ続きます。
    bool Activate()
    {
        if (Finished() || cooldown > 0)
        {
            return false;
        }
        Start();
        cooldown = PulseCooldownSec;
        pulse = PulseDurationSec;
        return true;
    }

    // dt は前のフレームから進んだ秒数です。タイマーは 0 で止めます。
    void Tick(float dt)
    {
        if (state != State::Playing)
        {
            return;
        }
        elapsed += dt;
        cooldown = std::max(0.f, cooldown - dt);
        pulse = std::max(0.f, pulse - dt);
        protection = std::max(0.f, protection - dt);
        if (Remaining() == 0)
        {
            state = State::Timeout;
        }
    }

    // 触れ続けても毎フレーム減点しないようにします。true のときだけ効果音を鳴らします。
    bool Hit()
    {
        if (state != State::Playing || pulse > 0 || protection > 0)
        {
            return false;
        }
        penalty += 3;
        protection = HitProtectionSec;
        if (Remaining() == 0)
        {
            state = State::Timeout;
        }
        return true;
    }
};
}
