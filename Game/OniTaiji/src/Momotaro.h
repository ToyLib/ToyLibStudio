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
    // 探索と戦闘の C++ 実装、Lua と共通の必要 Action を登録する。
    void RegisterBehaviors() override;
    // 技を中断せずに探索と戦闘を切り替えられる条件を登録する。
    void RegisterConditions() override;
    // JSON がない場合の初期構成と Designer の展開元を登録する。
    void RegisterStates() override;
};

} // namespace onitaiji
