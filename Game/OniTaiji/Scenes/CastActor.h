#pragma once

#include "KitCharacter/Character.h"
#include "KitBehavior/Agent.h"

namespace onitaiji {

// A scenario owns the animation and movement of its cast. No gameplay state is started.
class CastActor final : public toy::kit::TypedAgent<toy::kit::Character>
{
    toy::kit::Character body;
public:
    CastActor(toy::Application* app, const toy::kit::CharacterDesc& desc, const Vector3& pos)
        : body(app, desc)
    {
        body.SetPosition(pos);
        body.PlayAnimation(desc.idleClip);
    }
    void Update(float) override {}
    void ProcessInput(const toy::InputState&) override {}
    toy::kit::Character& GetBody() override { return body; }
    const toy::kit::Character& GetBody() const override { return body; }
    toy::kit::IBehavior* GetBehavior() override { return nullptr; }
    const toy::kit::IBehavior* GetBehavior() const override { return nullptr; }
};

} // namespace onitaiji
