#pragma once
#include "KitCharacter/StateMachinePresets.h"

namespace onitaiji {

// サボテンの巡回、戦闘、帰還を登録する。Action はすべて Kit のものを使う。
class Cactoro final : public toy::kit::CharacterModule
{
    void RegisterBehaviors() override;
    void RegisterStates() override;
public:
    // 再現性が必要な計測で、個体を生成する前に呼ぶ。
    static void SeedRandom(unsigned seed);
};

// Agent がどの条件でどこに遷移するかは、Define に集約する。
class CactoroStateMachine final : public toy::kit::StateMachinePreset
{
    void Define() override;
};

} // namespace onitaiji
