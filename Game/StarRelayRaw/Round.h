#pragma once
#include <algorithm>
#include <cmath>

namespace game_entry::StarRelayRaw {

// ゲームのルールを試すときはここから始めましょう。描画や入力がなくても、
// Start → Tick → Hit のように呼ぶだけで残り時間の変化を確認できます。
struct Round
{
    // Ready で待ち、移動か磁石で Playing に進みます。配達できれば Clear、時間を使い切れば Timeout です。
    enum class State { Ready, Playing, Clear, Timeout };
    State state = State::Ready;
    double elapsed = 0; // 実際にプレイした秒数。トゲの往復にも使います。
    int penalty = 0;    // トゲに触れた分だけ記録に加える秒数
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

    // 例として、開始 6 秒後にトゲに 1 回触れると、記録は 6 + 3 = 9 秒、残りは 25 − 9 = 16 秒です。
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

    // dt は今回の更新で進める秒数です。例えば毎秒 60 回の更新なら、1 回あたり約 1/60 秒です。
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
