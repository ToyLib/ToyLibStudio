#include "PeachCommands.h"
#include "FieldScene.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "KitUI/Menu/ActionBar.h"
#include "UI/UIStack.h"

namespace onitaiji
{
namespace
{
using toy::Button;
// 左は村の桃の力と同じ順。右は桃太郎の Field / Battle 入力に合わせる。
const std::array<toy::kit::ActionSlot, 8> kSlots{{
    {kPeachCommands[0].button, kPeachCommands[0].label, "Definitions/Textures/Items/Peach.png", Vector3{.22f, .59f, .38f}},
    {kPeachCommands[1].button, kPeachCommands[1].label, "Definitions/Textures/Items/Peach.png", Vector3{.18f, .46f, .78f}},
    {kPeachCommands[2].button, kPeachCommands[2].label, "Definitions/Textures/Items/Peach.png", Vector3{.68f, .29f, .23f}},
    {Button::DPadDown, "", "", {}},
    {Button::West, "跳躍", "", Vector3{.28f, .41f, .50f}},
    {Button::North, "", "", Vector3{.68f, .23f, .12f}, "ToyKit.FireProjectile"},
    {Button::East, "", "", Vector3{.24f, .34f, .60f}, "ToyKit.Melee"},
    {Button::South, "", "", Vector3{.12f, .46f, .38f}, "OniTaiji.Momotaro.Heal"}
}};
}

std::string FieldScene::CommandLabel(toy::Button button) const
{
    return ButtonLabel(toy::Button::L2) + "＋" + ButtonLabel(button);
}

void FieldScene::BindCommandBar()
{
    if (std::string_view(GetSceneID()) == "River")
    {
        return;
    }
    mCommandBar = CreateActor<toy::kit::ActionBar>(StandardFont(18), StandardFont(14), PlayerRuntime(), kSlots);
    Hud().Bind("CommandBar", toy::kit::HudSlotType::Panel, {Vector2(20, 554), Vector2(400, 148)},
        [this](const toy::UIRect& rect, const std::string&)
        {
            mCommandBar->SetPosition(Vector3{rect.Left() + rect.size.x / 2, rect.Top() + rect.size.y / 2, 0});
        },
        [this]
        {
            if (mCommandsBlocked || !mPlayer || mLost || mGroupFailed || GetApp()->GetUIStack()->IsGamePaused())
            {
                return false;
            }
            return mCommandBar->Held() || mPlayer->IsTargetLocked() || IsBattlePhase() || CanUsePeaches();
        },
        [this](bool visible) { mCommandBar->Show(visible); });
}

bool FieldScene::IsBattlePhase() const
{
    const auto& phase = Phases().Current();
    return phase.starts_with("Wave") || phase == "Duel" || phase == "MidBoss";
}

void FieldScene::BlockCommandInput()
{
    mCommandsBlocked = true;
    if (mCommandBar)
    {
        mCommandBar->Show(false);
    }
}

void FieldScene::ReadCommandInput(const toy::InputState& input)
{
    mCommandsBlocked = false;
    if (mCommandBar)
    {
        mCommandBar->Read(input);
    }
}

void FieldScene::UpdateCommandBar()
{
    if (mCommandBar && mPlayer)
    {
        const auto mp = mPlayer->Resource("MP").lock();
        const auto powers = AvailablePeaches();
        std::array<toy::kit::ActionSlotState, 8> states{};
        for (size_t i = 0; i < powers.size(); ++i)
        {
            states[i] = {powers[i], mCooldowns[i]};
        }
        mCommandBar->Paint(states, mp && mp->cooldown.IsActive());
    }
}
}
