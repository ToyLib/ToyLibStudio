#pragma once

#include "ToyLib.h"
#include "KitWorld/Prefab/Prefab.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/SensorComponent.h"

namespace tests {
using namespace toy::kit;

// Application::Initialize を呼ばず、物理ワールドと Actor のみを使う。
struct Body final : Prefab
{
    explicit Body(toy::Application* app) : Prefab(app) {}
    explicit Body(toy::Application& app) : Body(&app) {}
    bool visible = true;
    bool collisionEnabled = true;
    void SetVisible(bool value) override { visible = value; }
    void SetCollisionEnabled(bool value) override { collisionEnabled = value; }
    int playing = -1;
    void PlayAnimation(int clip, toy::AnimFlags) override { playing = clip; }
    float pausedIdleTime = 0.f;
    void UpdatePausedIdle(float dt) override { pausedIdleTime += dt; }
    std::vector<int> blends;
    void CrossFadeAnimation(int clip, float, toy::AnimFlags) override { blends.push_back(clip); }
    bool IsDefeated() const override { return defeated; }
    bool defeated = false;
    std::vector<toy::IntParameters> hits;
    void ReceiveHit(const toy::IntParameters& hit) override { hits.push_back(hit); }

    using Prefab::GetActor;
    using Prefab::GetSensorHits;
    using Prefab::SetupSensor;

    toy::ColliderComponent* AddCollider(float x, uint32_t flags, float z = 0)
    {
        auto* collider = GetActor()->CreateComponent<toy::ColliderComponent>();
        collider->SetFlags(flags);
        collider->SetEnabled(true);
        collider->GetBoundingVolume()->GetOBB()->pos = Vector3(x, 0, z);
        return collider;
    }

    toy::ColliderComponent* AddTarget(float screenX, float distance)
    {
        SetPosition(Vector3(0, 0, distance));
        auto* col = AddCollider(screenX, toy::C_ENEMY_TEAM | toy::C_BODY | toy::C_HURTBOX);
        TrackCollider(col);
        return col;
    }

    void Scan() { GetActor()->GetComponent<toy::SensorComponent>()->OnUpdate(0); }
};
} // namespace tests
