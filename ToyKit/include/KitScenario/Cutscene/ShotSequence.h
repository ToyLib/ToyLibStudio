#pragma once

#include <memory>

#include "KitScenario/Cutscene/Cutscene.h"
#include "KitScenario/Direction/DirectionDocument.h"
#include "KitScene/Layout/SceneLayoutDesc.h"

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
    if (shot.tracking)
    {
        throw std::invalid_argument("Use AppendShots for tracking");
    }
    timeline.Shot(origin + ShotOffset(shot.eye), origin + ShotOffset(shot.target), shot.blend);
}

struct ShotPlayback
{
    // 配置は再生が完了するまで保持する。
    const SceneLayoutDesc* layout{};
    std::function<void(std::size_t, const ShotSample&)> apply{};
};

// ショットと効果の時刻を同じ時計に載せる。座標変換と効果の実装は作品側が指定する。
template<class Transform>
void AppendShots(Cutscene& timeline, const CutDesc& cut, Transform transform,
                 const std::map<std::string, Cutscene::Action>& actions, ShotPlayback playback = {})
{
    std::multimap<float, Cutscene::Action> cues;
    // 明示的に登録された効果だけを発火する。区間や姿勢の時刻は単独でも保持できる。
    for (const auto& [name, action] : actions)
    {
        if (!action || !cut.cues.contains(name) || name == cut.rules.leadInCue ||
            std::ranges::find(cut.rules.captions, name) != cut.rules.captions.end())
        {
            throw std::invalid_argument("Invalid action binding: " + name);
        }
        cues.emplace(cut.cues.at(name), action);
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
    std::shared_ptr<const CutDesc> source;
    for (std::size_t index = 0; index < cut.shots.size(); ++index)
    {
        const auto& shot = cut.shots[index];
        const float start = elapsed;
        if (shot.tracking)
        {
            if (!source)
            {
                source = std::make_shared<CutDesc>(cut);
            }
            const auto frame = SampleShot(cut, index, Vector3::Zero, playback.layout, 0.f, start);
            timeline.Shot(frame.eye, frame.target, shot.blend);
        }
        else
        {
            timeline.Shot(transform(shot.eye), transform(shot.target), shot.blend);
        }
        const auto advance = [&](float until)
        {
            if (shot.tracking && until > elapsed)
            {
                timeline.Follow(until - elapsed, [source, playback, index, start, elapsed, until](float t)
                {
                    const float time = elapsed + (until - elapsed) * t;
                    const float progress = (time - start) / source->shots[index].duration;
                    const auto frame = SampleShot(*source, index, Vector3::Zero, playback.layout, progress, time);
                    if (playback.apply)
                    {
                        playback.apply(index, frame);
                    }
                    return std::pair{frame.eye, frame.target};
                });
            }
            else
            {
                timeline.Wait(until - elapsed);
            }
            elapsed = until;
        };
        const float end = elapsed + shot.duration;
        while (cue != cues.end() && cue->first <= end)
        {
            advance(cue->first);
            timeline.Do(cue->second);
            ++cue;
        }
        advance(end);
    }
}

inline void AppendShots(Cutscene& timeline, const CutDesc& cut, Vector3 origin,
                        const std::map<std::string, Cutscene::Action>& actions, ShotPlayback playback = {})
{
    AppendShots(timeline, cut, [origin](const auto& value)
    {
        return origin + ShotOffset(value);
    }, actions, playback);
}
}
