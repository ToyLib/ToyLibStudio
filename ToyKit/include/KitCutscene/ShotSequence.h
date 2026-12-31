#pragma once

#include "KitCutscene/Cutscene.h"
#include "KitStudio/DirectionDocument.h"

namespace toy::kit::cutscene
{
// ショットと効果の時刻を同じ時計に載せる。座標変換と効果の実装は作品側が指定する。
template<class Transform>
void AppendShots(Cutscene& timeline, const CutDesc& cut, Transform transform,
                 const std::map<std::string, Cutscene::Action>& actions)
{
    std::multimap<float, Cutscene::Action> cues;
    for (const auto& [name, time] : cut.cues)
    {
        // 字幕の切り替えは HUD が経過時間から読み取る。
        if (!name.starts_with("Caption"))
        {
            cues.emplace(time, actions.at(name));
        }
    }
    auto cue = cues.begin();
    float elapsed{};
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
}
