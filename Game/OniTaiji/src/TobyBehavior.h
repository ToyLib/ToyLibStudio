#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/CharacterModule.h"

namespace onitaiji {

// C++ と同じ ID を選んだ Lua 版もこの要求一覧を引き継ぐ。
class TobyBehavior : public toy::kit::Behavior
{
    std::vector<std::string> RequiredActions() const final
    {
        return {"ToyKit.Move", "ToyKit.Jump", "OniTaiji.Toby.SelectTarget", "OniTaiji.Toby.Release",
                "OniTaiji.Toby.Heal", "OniTaiji.Toby.Slash", "OniTaiji.Toby.Fire"};
    }
};

// Field と Battle は別々に差し替えられる。各 Input は対応する Lua の onInput と同じ順で判断する。
// ここでは要求する技を選び、MP やクールダウンによる実行可否は Action 側で判定する。
// KitGear/Scripts/Behaviors/Toby_Field.lua
// 探索中の Toby の操作を Action の要求に変換する。
class TobyField final : public TobyBehavior
{
    std::string Id() const override { return "OniTaiji.Toby.Field"; }
public:
    // 移動や対象選択を処理し、L2 の有無でロック解除と技の入力を分ける。
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

// KitGear/Scripts/Behaviors/Toby_Battle.lua
// 戦闘時の入力を担当する。探索時と独立して Lua 版に切り替えられる。
class TobyBattle final : public TobyBehavior
{
    std::string Id() const override { return "OniTaiji.Toby.Battle"; }
public:
    // 移動や対象選択と並行して、回復・斬撃・火球から一つの技を選ぶ。
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

} // namespace onitaiji
