#pragma once

namespace toy {

//-------------------------------------------------------------
// GameTime
// ・ゲーム内の時間を表す構造体
// ・日付／時／分／秒を保持し、時間帯を 0.0〜1.0 で返す便利関数つき
//-------------------------------------------------------------
struct GameTime
{
    int   day    { 1 };    // 午前 0 時を越えるたびに 1 日進む
    int   hour   { 12 };    // 0〜23
    int   minute { 0 };     // 0〜59
    float second { 0.0f };  // 秒（小数で滑らかに）

    // 1日のうちどれくらい経過したか（0.0〜1.0）
    float GetTimeOfDay01() const
    {
        float totalSec = hour * 3600.0f + minute * 60.0f + second;
        return totalSec / (24.0f * 3600.0f);
    }

    // 時間を「小数付きの時刻」として返す（例: 14.25 = 14:15）
    float GetHourFloat() const
    {
        return hour + minute / 60.0f + second / 3600.0f;
    }
};


//-------------------------------------------------------------
// TimeOfDaySystem
// ・ゲーム内の時間進行を管理するクラス
// ・Application が UI のポーズ中を除いて進め、EnvironmentSystem が描画用の時刻として読む。
//-------------------------------------------------------------
class TimeOfDaySystem
{
public:
    TimeOfDaySystem() = default;
    
    //---------------------------------------------------------
    // 更新
    //---------------------------------------------------------
    
    // deltaTime * timeScale ぶん時間を進める
    void Update(float deltaTime);
    
    
    //---------------------------------------------------------
    // 日付を維持して時刻を指定する。範囲外の値は各項目の上限・下限に収める。
    //---------------------------------------------------------
    
    // 通常の時計進行を一時的に置き換え、日付を保って最短方向に補間する。
    void TransitionTo(int hour, int minute, float seconds);
    void CancelTransition() { mDuration = 0; }

    void SetTime(int hour, int minute = 0, float second = 0.0f);
    
    
    //---------------------------------------------------------
    // 時間進行制御
    //---------------------------------------------------------
    
    // 実時間 1 秒に進めるゲーム内の秒数。0 以上で指定し、逆再生には使用しない。
    bool IsRunning() const { return mRunning; }
    float GetTimeScale() const { return mTimeScale; }
    void SetTimeScale(float scale) { mTimeScale = scale; } // 0 なら停止
    
    // 倍率を保ったまま時計を停止・再開する。雨や雪のアニメーションは継続する。
    void SetRunning(bool r) { mRunning = r; }
    
    
    //---------------------------------------------------------
    // 取得 API
    //---------------------------------------------------------
    
    const GameTime& GetGameTime()  const { return mTime; }
    
    // 0.0〜1.0 の昼夜割合（SkyDome で使用）
    float GetTimeOfDay01() const { return mTime.GetTimeOfDay01(); }
    
    // 小数時刻（影の角度などに使いやすい）
    float GetHourFloat() const { return mTime.GetHourFloat(); }
    
    // 純粋な時 / 分 / 秒
    int GetHour()   const { return mTime.hour;   }
    int GetMinute() const { return mTime.minute; }

    float GetSecond() const { return mTime.second; }

    
    
private:
    void ApplyTime(int hour, int minute, float second);
    double mStartSeconds {}, mOffsetSeconds {};
    float mElapsed {}, mDuration {};
    GameTime mTime      {};         // 現在のゲーム内時刻
    float    mTimeScale { 60.0f };  // 進行速度倍率（例: 60 = 1秒で1分進む）
    bool     mRunning   { true };   // 時間が進むかどうか
};

} // namespace toy
