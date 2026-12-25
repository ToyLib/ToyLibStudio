#pragma once
#include "KitCharacter/AttackAction.h"
#include "KitCharacter/CharacterModule.h"

namespace onitaiji {

// キャラクター ID「Momotaro」に対応する桃太郎の機能を定義する。MP や飛行中の火球は個体ごとの MomotaroState が持つ。
class Momotaro final : public toy::kit::CharacterModule
{
public:
    // 生成済みのプレイヤーから HUD 用の読み取り専用参照を取得する。
    static std::weak_ptr<const toy::kit::runtime::AbilityResource> Magic(
        const toy::kit::runtime::CharacterRuntime& player);

private:
    // 標準の近接攻撃に剣の演出を設定し、火球と回復を登録する。
    void RegisterActions() override;
};

} // namespace onitaiji
