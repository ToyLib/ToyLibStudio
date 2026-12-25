#pragma once
#include "KitCharacter/CharacterModule.h"

namespace onitaiji {

// キャラクター ID「Momotaro」に対応する桃太郎の機能を定義する。技と飛翔体の設定は Gear から読み込む。
class Momotaro final : public toy::kit::CharacterModule
{
private:
    // Gear のプレイヤー技と死亡時の処理を登録する。
    void RegisterActions() override;
};

} // namespace onitaiji
