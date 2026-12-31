#pragma once

#include "KitCutscene/ShotSequence.h"

namespace onitaiji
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
}
