#pragma once

#include "KitBehavior/IAgent.h"
#include <memory>
#include <optional>
#include <utility>

namespace toy::kit {

// 生成関数やシーンが、本体の型を保ったまま Agent を受け渡すための型。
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
    Vector3 position{};
    Quaternion rotation{Quaternion::Identity};
    std::optional<float> scale{};
};

// 単一の行動を持つ Prefab。複数状態のキャラクターは CharacterRuntime で扱う。
template<class TPrefab>
class Agent : public TypedAgent<TPrefab>
{
public:
    template<class... Args>
    Agent(toy::Application* app, std::unique_ptr<IBehavior> behavior, Args&&... args)
        : mBody(app, std::forward<Args>(args)...), mBehavior(std::move(behavior))
    {
        StartBehavior();
    }

    template<class... Args>
    Agent(toy::Application* app, const AgentPlacement& placement,
          std::unique_ptr<IBehavior> behavior, Args&&... args)
        : mBody(app, std::forward<Args>(args)...), mBehavior(std::move(behavior))
    {
        mBody.SetPosition(placement.position);
        mBody.SetRotation(placement.rotation);
        if (placement.scale)
        {
            mBody.SetScale(*placement.scale);
        }
        StartBehavior();
    }

    void Update(float dt) override
    {
        if (Ready() && !mUpdating)
        {
            mUpdating = true;
            mBehavior->OnUpdate(mBody, dt);
            mUpdating = false;
        }
    }

    void ProcessInput(const toy::InputState& input) override
    {
        if (Ready())
        {
            mBehavior->OnInput(mBody, input);
        }
    }

    void Stop() override { mStopped = true; }
    TPrefab& GetBody() override { return mBody; }
    const TPrefab& GetBody() const override { return mBody; }
    IBehavior* GetBehavior() override { return mBehavior.get(); }
    const IBehavior* GetBehavior() const override { return mBehavior.get(); }

private:
    bool Ready()
    {
        if (!mBehavior || mStopped || !mBody.IsActive())
        {
            return false;
        }
        if (!mStarted)
        {
            mStarted = true;
            mBehavior->OnStart(mBody);
            return !mStopped && mBody.IsActive();
        }
        return true;
    }

    void StartBehavior()
    {
        if (!mBehavior)
        {
            return;
        }
        Ready();
        mCollision = mBody.OnCollision().Subscribe([this](const CollisionEvent& event) {
            if (Ready())
            {
                mBehavior->OnCollision(mBody, event);
            }
        });
    }

    TPrefab mBody;
    std::unique_ptr<IBehavior> mBehavior;
    bool mStarted{};
    bool mStopped{};
    bool mUpdating{};
    std::shared_ptr<void> mCollision;
};

} // namespace toy::kit
