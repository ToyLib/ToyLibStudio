#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/CharacterModule.h"

namespace onitaiji {

// C++ と同じ ID を選んだ Lua 版もこの要求一覧を引き継ぐ。
class MomotaroBehavior : public toy::kit::Behavior
{
    std::vector<std::string> RequiredActions() const final
    {
        return {"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget", "ToyKit.ReleaseTarget",
                "OniTaiji.Momotaro.Heal", "ToyKit.Melee", "ToyKit.FireProjectile"};
    }
};

// Field と Battle は別々に差し替えられる。各 Input は対応する Lua の onInput と同じ順で判断する。
// ここでは要求する技を選び、MP やクールダウンによる実行可否は Action 側で判定する。
// KitGear/Scripts/Behaviors/Momotaro_Field.lua
// 探索中の Momotaro の操作を Action の要求に変換する。
class MomotaroField final : public MomotaroBehavior
{
    std::string Id() const override { return "OniTaiji.Momotaro.Field"; }
public:
    // 移動や対象選択を処理し、L2 の有無でロック解除と技の入力を分ける。
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

// KitGear/Scripts/Behaviors/Momotaro_Battle.lua
// 戦闘時の入力を担当する。探索時と独立して Lua 版に切り替えられる。
class MomotaroBattle final : public MomotaroBehavior
{
    std::string Id() const override { return "OniTaiji.Momotaro.Battle"; }
public:
    // 移動や対象選択と並行して、回復・斬撃・火球から一つの技を選ぶ。
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override;
};

} // namespace onitaiji
