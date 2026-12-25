#pragma once

namespace toy::kit {
// イベント名のカテゴリと配送先は独立して指定する。
enum class EventScope { Game, Scene, Phase, Self, Target, Broadcast };
}
