#pragma once

#include "KitBehavior/Agent.h"
#include "TestBody.h"

namespace tests {

// 所有・入力・更新の呼び出しを確かめるための最小の Agent。
class TestAgent final : public TypedAgent<Body>
{
public:
    TestAgent(toy::Application* app, std::unique_ptr<IBehavior> behavior)
        : mBody(app), mBehavior(std::move(behavior))
    {
        if (mBehavior) mBehavior->OnStart(mBody);
    }
    void Update(float dt) override
    {
        if (mBehavior && mBody.IsActive()) mBehavior->OnUpdate(mBody, dt);
    }
    void ProcessInput(const toy::InputState& state) override
    {
        if (mBehavior && mBody.IsActive()) mBehavior->OnInput(mBody, state);
    }
    Body& GetBody() override { return mBody; }
    const Body& GetBody() const override { return mBody; }
    IBehavior* GetBehavior() override { return mBehavior.get(); }
    const IBehavior* GetBehavior() const override { return mBehavior.get(); }

private:
    Body mBody;
    std::unique_ptr<IBehavior> mBehavior;
};

} // namespace tests
