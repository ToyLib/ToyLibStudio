#include "Engine/Core/ActorManager.h"
#include <algorithm>

namespace toy {

void ActorManager::Add(std::unique_ptr<Actor> actor)
{
    auto& list = mUpdating ? mPendingActors : mActors;
    list.push_back(std::move(actor));
}

void ActorManager::Destroy(Actor* actor)
{
    if (actor)
    {
        actor->DestroyActor();
    }
}

void ActorManager::ProcessInput(const InputState& state, bool uiCaptured)
{
    // 入力中に生成した個体は同じ入力を受けず、このフレームの Update には参加する。
    const auto count = mActors.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        auto* actor = mActors[i].get();
        if (actor->UsesUIStack())
        {
            continue; // UIStack が入力を配布する
        }
        if (uiCaptured && !actor->GetAlwaysReceiveInput())
        {
            continue;
        }
        actor->DispatchInput(state);
    }
}

void ActorManager::Update(float deltaTime, bool uiPaused, float environmentDt)
{
    mUpdating = true;
    for (auto& actor : mActors)
    {
        if (uiPaused && !actor->GetUpdateWhilePaused() && !actor->UsesUIStack())
        {
            if (actor->IsEnvironmentEffect() && environmentDt > 0.f)
            {
                actor->DispatchUpdate(environmentDt);
            }
            continue;
        }
        actor->DispatchUpdate(deltaTime);
    }
    mUpdating = false;
}

// 更新中に生成された Actor は初回の Update 前に描画されるため、ここでワールド変換を確定する。
void ActorManager::Finalize()
{
    for (auto& actor : mPendingActors)
    {
        if (actor->GetState() != Actor::State::Dead)
        {
            actor->ComputeWorldTransform();
        }
        mActors.push_back(std::move(actor));
    }
    mPendingActors.clear();

    // デストラクタが別の Actor を生成しても、回収中の配列を変更しない。
    std::vector<std::unique_ptr<Actor>> retired;
    for (auto& actor : mActors)
    {
        if (actor->GetState() == Actor::State::Dead)
        {
            retired.push_back(std::move(actor));
        }
    }
    if (!retired.empty())
    {
        std::erase(mActors, nullptr);
    }
}

std::vector<ActorManager::ActorInfo> ActorManager::Inspect() const
{
    std::vector<ActorInfo> result;
    result.reserve(mActors.size() + mPendingActors.size());
    for (const auto* list : {&mActors, &mPendingActors})
    {
        for (const auto& item : *list)
        {
            if (!item)
            {
                continue;
            }
            const Actor& actor = *item;
            ActorInfo info{actor.GetActorID(), typeid(actor), actor.GetState(),
                           list == &mPendingActors, actor.GetPosition(), actor.GetRotation(),
                           actor.GetScale(), {}};
            for (const auto* component : actor.GetAllComponents<Component>())
            {
                info.components.push_back({typeid(*component), component->GetUpdateOrder(),
                                           component->IsTickEnabled()});
            }
            result.push_back(std::move(info));
        }
    }
    return result;
}

void ActorManager::ApplyScreenLayouts()
{
    for (auto* list : { &mActors, &mPendingActors })
    {
        const auto count = list->size();
        for (std::size_t i = 0; i < count; ++i)
        {
            auto* actor = (*list)[i].get();
            if (actor->GetState() != Actor::State::Dead)
            {
                actor->OnViewportChanged();
            }
        }
    }
}

void ActorManager::Clear()
{
    mPendingActors.clear();
    mActors.clear();
}

} // namespace toy
