#include "ActionFactories.h"
#include "KitCharacter/Control/PlayerControls.h"

namespace toy::kit::runtime {

ActionSpec MakeSelectTargetAction()
{
    ActionSpec select{"ToyKit.SelectTarget", "L1 / R1 で対象を選択・切り替え",
        [](Character& body, const ActionRequest& request) {
            if (!request.input || !(request.input->Pressed(Button::L1) || request.input->Pressed(Button::R1)))
            {
                return false;
            }
            character::SelectPlayerTarget(body, *request.input);
            return true;
        }, true, true};
    select.allowWhileBusy = true;
    return select;
}

} // namespace toy::kit::runtime
