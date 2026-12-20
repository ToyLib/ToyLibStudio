#pragma once
#include "KitCharacter/CharacterRuntime.h"

namespace onitaiji {

// Field と Battle は別々に差し替えられる。各 Input は対応する Lua の onInput と同じ順で判断する。
// ここでは要求する技を選び、MP やクールダウンによる実行可否は Action 側で判定する。
// Assets/Scripts/PlayerField.lua
class PlayerField final : public toy::kit::runtime::Behavior
{
public:
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

// Assets/Scripts/PlayerBattle.lua
class PlayerBattle final : public toy::kit::runtime::Behavior
{
public:
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

} // namespace onitaiji
