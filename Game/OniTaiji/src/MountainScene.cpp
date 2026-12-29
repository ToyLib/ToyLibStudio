#include "MountainScene.h"
#include <algorithm>

namespace onitaiji {

void MountainScene::Update(float dt)
{
    UpdateBeacons();
    RegroupAtSummit();
    FieldScene::Update(dt);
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
            PlayParticle("Fire", body->GetPosition(), 1.f);
            mLit.insert(item.targetId);
        }
    }
}

} // namespace onitaiji
