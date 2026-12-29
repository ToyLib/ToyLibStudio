#include "MountainScene.h"
#include "Audio/SoundComponent.h"
#include "Physics/PhysWorld.h"
#include "Engine/Core/Application.h"
#include <algorithm>

namespace onitaiji {

void MountainScene::Update(float dt)
{
    TrackTrail(dt);
    UpdateBeacons();
    RegroupAtSummit();
    FieldScene::Update(dt);
}

void MountainScene::TrackTrail(float dt)
{
    if (!mPlayer || mPlayer->IsDefeated())
    {
        return;
    }
    // 山岳は一枚の高さマップ。岩や仲間の頭を復帰地点に含めない。
    const auto& world = *GetApp()->GetPhysWorld();
    const auto position = mPlayer->GetPosition();
    toy::GroundHit hit;
    const bool onMap = world.Terrain().HighestAt(position, hit);
    if (!mTrail.empty() && (!onMap || position.y < hit.y - 1.f))
    {
        mPlayer->SetPosition(mTrail.back());
        return;
    }
    // 入力後は重力更新より先に水平位置が進む。歩ける段差内なら地形の高さで記録する。
    if (onMap && mPlayer->IsGrounded() && world.Ground().IsWalkable(hit) &&
        std::abs(position.y - hit.y) <= mPlayer->Gravity()->GetMaxStepUp() &&
        (mTrail.empty() || (mTrail.back() - position).LengthSq() >= 1.f))
    {
        mTrail.emplace_back(position.x, hit.y, position.z);
        if (mTrail.size() > 16)
        {
            mTrail.pop_front();
        }
    }

    auto* bird = dynamic_cast<toy::kit::Character*>(PlacedPrefab("HisuiCompanion").Resolve());
    if (!bird || !bird->Gravity() || bird->IsDefeated() || !bird->IsActive())
    {
        mSeparated = 0.f;
        return;
    }
    // 通常の迂回を優先し、長時間取り残された場合だけ通過済みの山道へ戻す。
    const auto delta = bird->GetPosition() - position;
    constexpr float kSeparation = 13.f;
    if (delta.x * delta.x + delta.z * delta.z <= kSeparation * kSeparation)
    {
        mSeparated = 0.f;
        return;
    }
    mSeparated += dt;
    if (mSeparated < 4.f || !mPlayer->IsGrounded())
    {
        return;
    }
    for (auto it = mTrail.rbegin(); it != mTrail.rend(); ++it)
    {
        const auto offset = *it - position;
        const float distanceSq = offset.x * offset.x + offset.z * offset.z;
        if (distanceSq >= 12.25f && distanceSq <= 64.f && std::abs(offset.y) < 3.f)
        {
            bird->Gravity()->StopAltitudeControl();
            bird->SetPosition(*it);
            mSeparated = 0.f;
            return;
        }
    }
}

void MountainScene::RegroupAtSummit()
{
    if (!mPlayer || mPlayer->IsDefeated() ||
        (Phases().Current() != "Exploration" && Phases().Current() != "SummitReady"))
    {
        return;
    }
    // 峠で師匠の近くまで来たとき、折り返しに取り残された仲間を広場に呼び戻す。
    const auto& layout = *GetSceneLayoutDesc();
    const auto gate = std::ranges::find(layout.npcs, "Master", &toy::kit::PlacementDesc::targetId);
    if (gate == layout.npcs.end() || (mPlayer->GetPosition() - gate->position).LengthSq() > 25.f)
    {
        return;
    }
    constexpr float kRegroupDistance = 20.f;
    const auto party = PartyMembers();
    for (size_t i = 1; i < party.size(); ++i)
    {
        auto* ally = party[i].Resolve();
        if (!ally || ally->IsDefeated() ||
            (ally->GetPosition() - mPlayer->GetPosition()).LengthSq() <= kRegroupDistance * kRegroupDistance)
        {
            continue;
        }
        Vector3 point = gate->position + Vector3(-3.f * static_cast<float>(i), 0, -3.f);
        if (SnapToTop(point))
        {
            if (auto* character = dynamic_cast<toy::kit::Character*>(ally); character && character->Gravity())
            {
                character->Gravity()->StopAltitudeControl();
            }
            ally->SetPosition(point);
        }
    }
}

void MountainScene::UpdateBeacons()
{
    if (!GetSceneLayoutDesc())
    {
        return;
    }
    for (const auto& item : GetSceneLayoutDesc()->staticObjects)
    {
        if (item.type != "Object/Beacon" || mLit.contains(item.targetId))
        {
            continue;
        }
        const auto& goals = Phases().Objectives();
        if (Phases().Current() == "Exploration"
            && (!goals.contains(item.targetId) || !goals.at(item.targetId).Complete()))
        {
            continue;
        }
        if (auto* body = PlacedPrefab(item.targetId).Resolve())
        {
            auto* actor = body->GetActorHandle().Resolve();
            if (!actor)
            {
                continue;
            }
            PlayParticle("Fire", body->GetPosition(), 1.f);
            auto* sound = actor->CreateComponent<toy::SoundComponent>();
            sound->SetSound("Definitions", "SE/fire.wav");
            sound->Enable3DSound(true);
            sound->SetLoop(true);
            sound->Play();
            mLit.insert(item.targetId);
        }
    }
}

} // namespace onitaiji
