#pragma once

#include "Input/InputSystem.h"
#include "KitUI/StandardUI.h"
#include "KitUI/Menu.h"

#include <functional>
#include <string>
#include <vector>
#include <utility>

namespace toy::kit {

// ConfirmDialogActor を重ねる。キャンセル時は元の選択位置に戻る。
// dialog はメニューの項目が使われる間、シーンが保持する。
inline MenuAction ConfirmedPauseItem(auto& dialog, std::string label, std::string question,
                                        std::function<void()> confirmed)
{
    return {std::move(label), [&dialog, question = std::move(question), confirmed = std::move(confirmed)] {
        dialog.Show(question, [confirmed](bool yes) {
                    if (yes && confirmed)
                    {
                        confirmed();
                    }
                });
    }, false};
}

//============================================================
// PauseMenuDesc
//  - GameFlow::EnablePauseMenu() に渡す設定
//  - 項目は「再開 → Scene の項目 → items → やり直す → タイトルへ」の順に並ぶ
//============================================================
struct PauseMenuDesc
{
    bool restart { false };
    std::string titleScene;
    std::string restartText { "やり直す" };
    std::string titleText { "タイトルへ" };

    // ゲーム全体の項目（どの Scene でも出る）
    // 特定のシーンにだけ表示する項目は IScene::GetPauseMenuItems() で返す。
    std::vector<MenuItemDesc> items;
    std::string menuId; // プロジェクト共通の追加項目

    // 先頭の「再開」の表示名
    std::string resumeText { "再開" };

    // 開閉ボタン（開いている間にもう一度押すと再開）
    toy::Button toggleButton { toy::Button::Start };

    // 見た目・配置（pauseGame は常に true として扱う）
    toy::ChoiceListActor::Desc list = StandardUI::Menu();
};

} // namespace toy::kit
