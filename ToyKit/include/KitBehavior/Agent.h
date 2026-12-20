#pragma once

#include "KitBehavior/IAgent.h"
#include "KitBehavior/AgentStates.h"
#include <memory>
#include <optional>
#include <utility>

namespace toy::kit {

// Shared by the legacy Agent and CharacterRuntime at factory and spawn boundaries.
template<class TPrefab>
class TypedAgent : public IAgent
{
public:
    virtual TPrefab& GetBody() override = 0;
    virtual const TPrefab& GetBody() const override = 0;
};

// OnStart で初期位置を参照する行動には、生成時にこの配置を渡す。
struct AgentPlacement
{
    Vector3 position { Vector3::Zero };
    Quaternion rotation { Quaternion::Identity };
    std::optional<float> scale {};
};

//=============================================================================
// Agent<TPrefab>
//  TPrefab（Character 等）1体分の Prefab と、その振る舞い
//  （IBehavior）を組み合わせて保持する汎用 Game Logic ラッパー。
//
//  TPrefab 固有の設定（ターゲット指定など）は、Agent に渡す前に
//  IBehavior 側で済ませておく（例: ChaseBehavior::SetTarget）。
//=============================================================================
template<class TPrefab>
class Agent : public TypedAgent<TPrefab>
{
public:
    template<class... Args>
    Agent(toy::Application* app, std::unique_ptr<IBehavior> behavior, Args&&... args)
        : mBody(app, std::forward<Args>(args)...)
        , mStates(mBody, std::move(behavior))
    {
        StartBehavior();
    }

    template<class... Args>
    Agent(toy::Application* app, const AgentPlacement& placement,
          std::unique_ptr<IBehavior> behavior, Args&&... args)
        : mBody(app, std::forward<Args>(args)...)
        , mStates(mBody, std::move(behavior))
    {
        mBody.SetPosition(placement.position);
        mBody.SetRotation(placement.rotation);
        if (placement.scale)
        {
            mBody.SetScale(*placement.scale);
        }
        StartBehavior();
    }

    template<class... Args>
    Agent(toy::Application* app, AgentStateBuilder states, Args&&... args)
        : mBody(app, std::forward<Args>(args)...), mStates(mBody, std::move(states))
    {
        StartBehavior();
    }

    template<class... Args>
    Agent(toy::Application* app, const AgentPlacement& placement, AgentStateBuilder states, Args&&... args)
        : mBody(app, std::forward<Args>(args)...), mStates(mBody, std::move(states))
    {
        mBody.SetPosition(placement.position);
        mBody.SetRotation(placement.rotation);
        if (placement.scale)
        {
            mBody.SetScale(*placement.scale);
        }
        StartBehavior();
    }

    void Update(float dt) override { mStates.Update(dt); }
    void ProcessInput(const toy::InputState& state) override { mStates.Input(state); }
    void Stop() override { mStates.Stop(); }

    TPrefab& GetBody() override { return mBody; }
    const TPrefab& GetBody() const override { return mBody; }
    IBehavior* GetBehavior() override { return mStates.Behavior(); }
    const IBehavior* GetBehavior() const override { return mStates.Behavior(); }
    AgentStates* States() override { return &mStates; }
    const AgentStates* States() const override { return &mStates; }

private:
    void StartBehavior()
    {
        mBody.OnCollision().Connect([this](const CollisionEvent& e) { mStates.Collision(e); });
        mStates.Start();
    }

    TPrefab mBody;
    AgentStates mStates;
};

} // namespace toy::kit
