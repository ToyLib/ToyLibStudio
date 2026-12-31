#pragma once

#include "KitCutscene/Cutscene.h"
#include "KitStudio/DirectionDocument.h"
#include "KitScene/SceneLayoutDesc.h"

namespace toy::kit::cutscene
{
inline Vector3 ShotOffset(const std::array<float, 3>& value)
{
    return Vector3(value[0], value[1], value[2]);
}

struct ShotSample
{
    Vector3 eye;
    Vector3 target;
    Vector3 subject;
};

inline ShotSample SampleShot(const CutDesc& cut, std::size_t index, Vector3 origin,
                             const SceneLayoutDesc* layout, float progress, float elapsed)
{
    const auto& shot = cut.shots.at(index);
    if (!shot.tracking)
    {
        return {origin + ShotOffset(shot.eye), origin + ShotOffset(shot.target), origin};
    }
    const auto& track = *shot.tracking;
    if (!layout)
    {
        throw std::invalid_argument("Tracking requires a layout");
    }
    const auto position = [&](const auto& placements) -> const PlacementDesc*
    {
        const auto it = std::ranges::find(placements, track.subject, &PlacementDesc::targetId);
        return it == placements.end() ? nullptr : &*it;
    };
    const auto* actor = position(layout->staticObjects);
    if (!actor)
    {
        actor = position(layout->npcs);
    }
    if (!actor)
    {
        throw std::invalid_argument("Missing subject: " + track.subject);
    }
    auto subject = actor->position;
    const float t = std::clamp(progress, 0.f, 1.f);
    if (!track.destination.empty())
    {
        const auto* end = layout->FindMarker(track.destination);
        if (!end)
        {
            throw std::invalid_argument("Missing destination: " + track.destination);
        }
        subject = Vector3::Lerp(subject, end->position, t * t * (2.f - t));
    }
    subject.y += track.bobHeight * std::sin(elapsed * track.angularSpeed);
    auto eye = ShotOffset(shot.eye);
    if (track.travelEye)
    {
        eye = Vector3::Lerp(ShotOffset(cut.shots.at(index - 1).eye), eye, t);
    }
    return {eye, subject + ShotOffset(shot.target) + Vector3(0, 0, track.leadZ * (1.f - t)), subject};
}

// 配置や手元を基準に、ショットごとに異なる原点を使う。
inline void StageShot(toy::kit::cutscene::Cutscene& timeline, const toy::kit::ShotDesc& shot, Vector3 origin)
{
    timeline.Shot(origin + ShotOffset(shot.eye), origin + ShotOffset(shot.target), shot.blend);
}

// ショットと効果の時刻を同じ時計に載せる。座標変換と効果の実装は作品側が指定する。
template<class Transform>
void AppendShots(Cutscene& timeline, const CutDesc& cut, Transform transform,
                 const std::map<std::string, Cutscene::Action>& actions)
{
    std::multimap<float, Cutscene::Action> cues;
    for (const auto& [name, time] : cut.cues)
    {
        // 字幕の切り替えは HUD が経過時間から読み取る。
        const bool boundary = std::ranges::any_of(cut.parallel, [&](const auto& entry)
        {
            return entry.second.begin == name || entry.second.end == name;
        });
        if (name != "LeadIn" && !name.starts_with("Caption") && (!boundary || actions.contains(name)))
        {
            cues.emplace(time, actions.at(name));
        }
    }
    auto cue = cues.begin();
    float elapsed{};
    while (cue != cues.end() && cue->first < cut.LeadIn())
    {
        timeline.Wait(cue->first - elapsed).Do(cue->second);
        elapsed = cue->first;
        ++cue;
    }
    timeline.Wait(cut.LeadIn() - elapsed);
    elapsed = cut.LeadIn();
    for (const auto& shot : cut.shots)
    {
        timeline.Shot(transform(shot.eye), transform(shot.target), shot.blend);
        const float end = elapsed + shot.duration;
        while (cue != cues.end() && cue->first <= end)
        {
            timeline.Wait(cue->first - elapsed).Do(cue->second);
            elapsed = cue->first;
            ++cue;
        }
        timeline.Wait(end - elapsed);
        elapsed = end;
    }
}

inline void AppendShots(Cutscene& timeline, const CutDesc& cut, Vector3 origin,
                        const std::map<std::string, Cutscene::Action>& actions)
{
    AppendShots(timeline, cut, [origin](const auto& value)
    {
        return origin + ShotOffset(value);
    }, actions);
}
}
