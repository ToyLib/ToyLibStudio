#pragma once

#include "SettingsFile.h"

#include <string>
#include <vector>

namespace toy::launcher
{

enum class SettingsPage
{
    Application,
    Renderer,
    Input
};

//=============================================================================
// SettingsPanel
//  アプリケーション、描画、入力の各設定を編集する。
//  ページを移動しても、保存または取り消しまで各ページの編集内容を保持する。
//=============================================================================
class SettingsPanel
{
public:
    SettingsPanel();
    bool LightTheme() const { return mLightTheme; }

    // 現在のウィンドウの残りの領域に、1ページ分を描く
    void Draw(SettingsPage page);

    bool IsDirty(SettingsPage page) const;
    bool HasUnsaved() const;

    // 変更したファイルをすべて保存する。失敗したら false で、failed にそのページが入る
    bool SaveAll(SettingsPage& failed);

private:
    // InputConfig の1行 (カンマ区切りで編集する)
    struct ButtonRow
    {
        std::string name;
        std::string keyboard;
        std::string gamepad;
    };

    SettingsFile& File(SettingsPage page);
    void ReadButtonRows();
    void WriteButtonRows();
    void DrawInputTable();
    bool Save(SettingsPage page);

    void ApplyToolSettings();
    bool mLightTheme = false;
    SettingsFile mApplication { "Application_Settings.json" };
    SettingsFile mRenderer    { "Renderer_Settings.json" };
    SettingsFile mInput       { "InputConfig.json" };
    std::vector<ButtonRow> mButtonRows;
};

} // namespace toy::launcher
