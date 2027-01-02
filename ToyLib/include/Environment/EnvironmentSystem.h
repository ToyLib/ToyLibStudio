#pragma once
#include "Environment/WeatherTransition.h"
#include <memory>
#include <optional>

namespace toy {
class Application;
class StandaloneActor;

// 一時的な環境の切り替えに使う。ゲーム内の時計は別に管理する。
struct EnvironmentSnapshot
{
    EnvironmentSettings settings{};
    detail::WeatherTransition transition{};
    float effectSeconds{};
};

// Application が所有し、Actor 更新後に時計から空・照明・霧・画面効果を計算する。
// 初めて設定を適用するまでは描画用 Actor を作らず、ゲーム側の照明を維持する。
class EnvironmentSystem
{
public:
    explicit EnvironmentSystem(Application& app);
    ~EnvironmentSystem();

    // 設定全体を置き換え、現在時刻で即座に評価する。一部だけ変更する場合は Settings() を
    // 値としてコピーして編集し、ここへ渡す。繰り返し適用しても復元先は変わらない。
    void Configure(const EnvironmentSettings& settings);

    EnvironmentSnapshot Capture() const { return {mSettings, mTransition, mSeconds}; }
    void Restore(const EnvironmentSnapshot& snapshot);
    float WeatherFadeRemaining() const { return mTransition.RemainingSeconds(); }

    // 空だけを切り替える。Space の間は画面効果を隠し、戻すときに元の設定を使う。
    void SetSky(SkyMode mode);
    // 強度は雨・雪・画面の霧に掛ける倍率（0〜1）。省略すると毎回 1 に戻る。
    void SetWeather(WeatherType type, float intensity = 1.f);

    // 現在の見た目から遷移する。同じ目標への再指定では進行を維持する。
    void TransitionWeather(WeatherType type, float intensity, float durationSec);

    // 描画用 Actor を解放し、初回設定前の照明と霧に戻す。ゲーム内時計はそのまま進む。
    void Clear();
    bool Active() const { return mActive; }

    // Settings は入力値、State は直近の評価結果。前フレームの値を残すときはコピーする。
    const EnvironmentSettings& Settings() const { return mSettings; }
    const EnvironmentState& State() const { return mState; }

    // 雲や画面効果の経過秒数。時計の速度倍率から独立し、通常のポーズ中は停止し、会話中は進む。
    float EffectSeconds() const { return mSeconds; }

private:
    friend class Application;
    void Update(float dt);
    void SyncViews();
    std::unique_ptr<StandaloneActor> mSky, mScreen, mSpace;
    Application& mApp;
    bool mActive{};
    float mSeconds{};
    detail::WeatherTransition mTransition{};
    EnvironmentSettings mSettings{};
    EnvironmentState mState{};
    std::optional<EnvironmentSettings::Lighting> mPrevious;
    FogInfo mPreviousFog;
};
} // namespace toy
