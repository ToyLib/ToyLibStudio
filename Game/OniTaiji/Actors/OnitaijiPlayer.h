#pragma once
#include "KitCharacter/AttackAction.h"

namespace onitaiji {

// Player の Action・Behavior・遷移条件を同じレジストリに登録する。
// hud はプレイヤー生成時に書き込むため、呼び出し元は生成まで参照先を保持する。
// Designer のプレビューなど、魔法ゲージを表示しない場合は省略できる。
void RegisterPlayer(toy::kit::runtime::CharacterRegistry& registry,
                    std::weak_ptr<const toy::kit::runtime::AbilityResource>* hud = nullptr);

} // namespace onitaiji
