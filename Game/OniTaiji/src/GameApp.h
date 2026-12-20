#pragma once

#include "KitCore/GameApplication.h"

namespace game_entry::OniTaiji {

// Studio と単体起動で同じゲーム設定を使う。シーンを追加するときは ConfigureGame に登録する。
class Application final : public toy::kit::GameApplication
{
public:
    // プロジェクトの識別名とウィンドウに表示するタイトルを設定する。
    Application() : toy::kit::GameApplication("OniTaiji", "Oni Taiji") {}

private:
    // シーンとポーズメニューを登録し、初期シーンの選択を GameFlow に委ねる。
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};

} // namespace game_entry::OniTaiji
