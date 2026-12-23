#pragma once
#include "KitCharacter/CharacterModule.h"

namespace onitaiji {

class Noriko final : public toy::kit::CharacterModule
{
    // NorikoNew.glb の単発動作。再生時間は Lua に複製せず、実際のクリップの終了を待つ。
    class Gesture final : public toy::kit::runtime::ActionInstance
    {
        int clip;

    public:
        explicit Gesture(int clip) : clip(clip) {}

        void Start(toy::kit::Character& body, const toy::kit::runtime::ActionRequest&) override
        {
            body.PlayAnimationOnce(clip, toy::OnceOptions{.blendIn = .1f, .next = 0});
        }

        toy::kit::runtime::ActionStatus Update(toy::kit::Character& body, float) override
        {
            using toy::kit::runtime::ActionStatus;
            return body.IsPlayingAnimationOnce() ? ActionStatus::Running : ActionStatus::Completed;
        }
    };

    void RegisterActions() override
    {
        auto gesture = [this](const char* id, const char* description, int clip) {
            toy::kit::runtime::ActionSpec spec;
            spec.id = id;
            spec.description = description;
            spec.policy.channels = {"Movement"};
            spec.create = [clip] { return std::make_unique<Gesture>(clip); };
            Registry().RegisterAction(std::move(spec));
        };
        gesture("OniTaiji.Noriko.Punch", "猫パンチで威嚇する", 3);
        gesture("OniTaiji.Noriko.Sit", "おすわりして見回す", 4);
        gesture("OniTaiji.Noriko.Stretch", "前足を伸ばして伸びをする", 5);
    }
};

} // namespace onitaiji
