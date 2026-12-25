#pragma once

namespace toy::kit {
// イベント名のカテゴリと配送先は独立して指定する。
enum class EventScope { Game, Scene, Phase, Self, Target, Broadcast };

// 既定値での到達可否は編集時の助言。実行時は発行者が選んだ実際の scope を使う。
constexpr bool ReachesSceneTransitions(EventScope scope)
{
    return scope == EventScope::Game || scope == EventScope::Scene;
}

constexpr bool ReachesPhaseTransitions(EventScope scope)
{
    return scope == EventScope::Phase || ReachesSceneTransitions(scope);
}
}
