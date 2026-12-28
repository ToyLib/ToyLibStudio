#pragma once
#include "KitCharacter/Module/CharacterModule.h"

namespace onitaiji {

// GameApp.cpp の Register<Momotaro>() で作品に組み込むモジュール。
// 技は KitGear/Characters/Momotaro.json の actionDefinitions、飛翔体は各技の projectile から辿れる。
class Momotaro final : public toy::kit::CharacterModule
{
private:
    // Gear のプレイヤー技と死亡時の処理を登録する。
    void RegisterActions() override;
};

} // namespace onitaiji
