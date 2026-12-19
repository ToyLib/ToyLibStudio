// Environment/WeatherTypes.h
#pragma once

namespace toy {

//======================================================================
// 数値は空のシェーダーと ToyKit の天候名配列で共有する。追加時は両方の対応を確認する。
//======================================================================
enum class WeatherType
{
    SIMPLE = 0,  // 最低限の空。雲/太陽/月なし。夜は星のみ
    CLEAR,       // 快晴
    CLOUDY,      // 曇り
    RAIN,        // 雨
    STORM,       // 嵐（雷雨などを含む）
    SNOW         // 雪
};

// 快晴の視程を 1 とした距離倍率。画面オーバーレイの霧量とは独立。
constexpr float WeatherFogFactor(WeatherType type)
{
    switch (type)
    {
    case WeatherType::SIMPLE: return 1.2f;
    case WeatherType::CLEAR:  return 1.f;
    case WeatherType::CLOUDY: return .8f;
    case WeatherType::RAIN:   return .6f;
    case WeatherType::STORM:  return .3f;
    case WeatherType::SNOW:   return .4f;
    }
    return 1.f;
}

} // namespace toy
