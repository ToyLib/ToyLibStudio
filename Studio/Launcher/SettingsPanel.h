#pragma once

#include "InputSettingsPanel.h"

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
    bool ProcessEvent(const SDL_Event& event) { return mInputPanel.ProcessEvent(event); }
    bool LightTheme() const { return mLightTheme; }

    // 現在のウィンドウの残りの領域に、1ページ分を描く
    void Draw(SettingsPage page);

    bool IsDirty(SettingsPage page) const;
    bool HasUnsaved() const;

    // 変更したファイルをすべて保存する。失敗したら false で、failed にそのページが入る
    bool SaveAll(SettingsPage& failed);

private:
    SettingsFile& File(SettingsPage page);
    bool Save(SettingsPage page);

    void ApplyToolSettings();
    bool mLightTheme = false;
    SettingsFile mApplication { "Application_Settings.json" };
    SettingsFile mRenderer    { "Renderer_Settings.json" };
    SettingsFile mInput       { "InputConfig.json" };
    InputSettingsPanel mInputPanel;
};

} // namespace toy::launcher
