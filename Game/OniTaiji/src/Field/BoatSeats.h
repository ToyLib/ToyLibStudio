#pragma once

#include "Utils/MathUtil.h"
#include <array>

namespace onitaiji
{
// 船首から桃太郎、以降は kGuardians と同じ順。出航と接岸で立ち位置を揃える。
inline const std::array kBoatSeats{
    Vector3(0, .83f, -1.71f), Vector3(-.68f, .34f, .85f),
    Vector3(0, 2.7f, 1.9f), Vector3(.68f, .34f, .85f)
};
}
