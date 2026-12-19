#include "TestSupport.h"
#include "../../Game/OniTaiji/Actors/PlayerBehavior.h"

namespace tests {
void RunOniTaijiTests()
{
    using toy::Button;
    auto requests = [](std::initializer_list<Button> keys) {
        struct Recorder {
            std::vector<std::string> ids;
            void Request(std::string id, const toy::InputState* = nullptr) { ids.push_back(id); }
        } recorder;
        onitaiji::RequestPlayerActions(recorder, toy::InputState::FromPressed(keys));
        return recorder.ids;
    };
    using List = std::vector<std::string>;
    CHECK((requests({Button::L2, Button::B, Button::X, Button::Y}) == List{"ToyKit.Move", "OniTaiji.Heal"}));
    CHECK((requests({Button::L2, Button::B, Button::Y}) == List{"ToyKit.Move", "OniTaiji.Slash"}));
    CHECK((requests({Button::L2, Button::Y}) == List{"ToyKit.Move", "OniTaiji.Fire"}));
    CHECK((requests({Button::B}) == List{"ToyKit.Move", "OniTaiji.Release"}));
    CHECK((requests({Button::R1, Button::A}) == List{"ToyKit.Move", "ToyKit.Jump", "OniTaiji.SelectTarget"}));
    CHECK(requests({Button::Y}) == List{"ToyKit.Move"});
    CHECK(requests({}) == List{"ToyKit.Move"});
    CHECK((requests({Button::L1, Button::L2, Button::B}) ==
           List{"ToyKit.Move", "OniTaiji.SelectTarget", "OniTaiji.Slash"}));
}
} // namespace tests
