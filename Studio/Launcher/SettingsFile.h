#pragma once

#include "json.hpp"

#include <string>
#include <optional>

namespace toy::launcher
{

//=============================================================================
// SettingsFile
//  既定値に環境ごとの設定を重ねた、ファイル 1 件分の編集状態。
//  画面に表示しない項目とキーの順序を保存時にも保つため、ordered_json を使う。
//=============================================================================
struct SettingsFile
{
    const char* fileName; // "Application_Settings.json" など

    nlohmann::ordered_json data;
    std::string error;    // 読み書きのエラー (無ければ空)
    bool loaded { false };  // false の間は保存しない (壊れたファイルを上書きしない)
    std::optional<nlohmann::ordered_json> original;
    bool dirty  { false };   // 未保存の変更がある
};

// デフォルト値に Game/Settings/System/ の内容を重ねて読み込む
void LoadSettingsFile(SettingsFile& file);

// デフォルト値を読み込む (保存はしない)
void LoadDefaultSettings(SettingsFile& file);

// Game/Settings/System/ に保存する
bool SaveSettingsFile(SettingsFile& file);

} // namespace toy::launcher
