#pragma once

#include "KitCutscene/Cutscene.h"
#include "KitStudio/DirectionDocument.h"

namespace toy::kit::cutscene
{
inline Vector3 ShotOffset(const std::array<float, 3>& value)
{
    return Vector3(value[0], value[1], value[2]);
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
