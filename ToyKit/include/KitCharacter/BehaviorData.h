#pragma once

#include <string>
#include <map>
#include <vector>

#include "KitCharacter/Behavior/CombatBehaviorDesc.h"
#include "KitBehavior/FleeBehaviorDesc.h"

namespace toy::kit::character {

// 逃走パターンの距離と時間。クリップは CharacterMotions から各 Action に渡す。
inline toy::kit::FleeBehaviorDesc MakeDefaultFleeDesc()
{
    toy::kit::FleeBehaviorDesc desc;
    desc.loseDistance = 30.0f;
    desc.moveSpeed    = 6.0f;
    desc.stopRange    = 4.0f;
    desc.fleeDurationMax = 2.5f;
    return desc;
}

// 追従の開始と停止、戦闘を切り上げてから合流するまでの距離をそれぞれ指定する。
struct CompanionDesc
{
    float followDistance    { 4.f };
    float stopDistance      { 2.f };
    float maxLeaderDistance { 20.f };
    float returnDistance    { 4.f };
};

using BehaviorArgs = std::map<std::string, float>;

struct StateDefinition
{
    std::string id;
    std::string behavior;
    std::string script;
    BehaviorArgs parameters;
    std::string implementation = "C++";
    std::string parameterSchema{}; // Empty means use the assigned Behavior's declaration.
};

struct BehaviorData
{
    float disengageDistance         { 37.5f };
    toy::kit::FleeBehaviorDesc flee { MakeDefaultFleeDesc() };
    CombatPersonality personality;
    TargetingDesc targeting;
    CombatStyle style { CombatStyle::Custom };
    // C++ からプリセットの数値を直接調整した場合も、保存時に上書きしない。
    // 選択中のプリセットと実際の設定が異なる場合、表示用のスタイルは Custom になる。
    CombatStyle GetCombatStyle() const
    {
        return personality == MakeCombatPersonality(style, personality) ? style : CombatStyle::Custom;
    }

    void SetCombatStyle(CombatStyle value)
    {
        personality = MakeCombatPersonality(value, personality);
        style = value;
    }
};

// JSON とスライダーが同じ項目と範囲を使うようにする。
// クリップ番号は CharacterMotions を正とし、ここでは行動の調整値だけを扱う。
template<class T>
struct BehaviorParameter
{
    const char* key;
    const char* label;
    float T::* member;
    float min;
    float max;
    const char* help; // Character Designer のツールチップに表示する説明
};

inline constexpr BehaviorParameter<toy::kit::FleeBehaviorDesc> FleeParameters[] = {
    {"moveSpeed", "Flee speed", &toy::kit::FleeBehaviorDesc::moveSpeed, .1f, 20,
        "逃げるときの移動速度です。"},
    {"loseDistance", "Lose distance", &toy::kit::FleeBehaviorDesc::loseDistance, 1, 120,
        "相手がこれより離れると見失います。"},
    {"stopRange", "Stop range", &toy::kit::FleeBehaviorDesc::stopRange, 0, 25,
        "相手がこの距離以内まで来ると、逃げずに立ち止まります。0 で無効です。"},
    {"resumeFleeDistance", "Resume distance", &toy::kit::FleeBehaviorDesc::resumeFleeDistance, 0, 60,
        "相手がこの距離以内にいると、すぐに逃げます。\n様子見の後も、この距離以内ならまた逃げます。"},
    {"fleeDurationMin", "Flee min (s)", &toy::kit::FleeBehaviorDesc::fleeDurationMin, .1f, 10,
        "1回の逃走を続ける時間の下限（秒）です。"},
    {"fleeDurationMax", "Flee max (s)", &toy::kit::FleeBehaviorDesc::fleeDurationMax, .1f, 10,
        "1回の逃走を続ける時間の上限（秒）です。"},
    {"observeDurationMin", "Watch min (s)", &toy::kit::FleeBehaviorDesc::observeDurationMin, .1f, 10,
        "逃げた後に様子を見る時間の下限（秒）です。"},
    {"observeDurationMax", "Watch max (s)", &toy::kit::FleeBehaviorDesc::observeDurationMax, .1f, 10,
        "逃げた後に様子を見る時間の上限（秒）です。"},
};

inline constexpr BehaviorParameter<CombatPersonality> CombatParameters[] = {
    {"moveSpeed", "Chase speed", &CombatPersonality::moveSpeed, .1f, 20,
        "相手を追いかけるときの移動速度です。"},
    {"attackRange", "Attack range", &CombatPersonality::attackRange, .1f, 20,
        "攻撃開始距離の上限です。踏み込みを含めて届くまで追跡します。\n当たる範囲は Collider の Attack で調整します。"},
    {"attackCooldownSec", "Cooldown (s)", &CombatPersonality::attackCooldownSec, 0, 10,
        "追跡を始めてから攻撃できるようになるまでの時間（秒）です。"},
    {"retreatSpeed", "Retreat speed", &CombatPersonality::retreatSpeed, .1f, 20,
        "攻撃の後に離脱するときの移動速度です。"},
    {"retreatSec", "Retreat (s)", &CombatPersonality::retreatSec, .1f, 10,
        "離脱して走る時間（秒）です。"},
    {"observeSec", "Watch (s)", &CombatPersonality::observeSec, .1f, 10,
        "離脱した後に相手の様子を見る時間（秒）です。"},
    {"strafeSpeed", "Strafe speed", &CombatPersonality::strafeSpeed, .1f, 20,
        "相手の周りを横移動するときの速度です。"},
    {"strafeSec", "Strafe (s)", &CombatPersonality::strafeSec, .1f, 10,
        "横移動を続ける時間（秒）です。"},
    {"retreatChance", "Retreat chance", &CombatPersonality::retreatChance, 0, 1,
        "攻撃の後に離脱する確率（0～1）です。\n相手が Attack range の2倍以内にいるときに抽選します。"},
    {"lowHpRatio", "Low HP threshold", &CombatPersonality::lowHpRatio, 0, 1,
        "残り HP が最大 HP のこの割合（0～1）以下になると、\n離脱の確率に Low HP retreat を使います。"},
    {"lowHpRetreatChance", "Low HP retreat", &CombatPersonality::lowHpRetreatChance, 0, 1,
        "HP が少ないときに、攻撃の後で離脱する確率（0～1）です。"},
    {"strafeAfterObserveChance", "Watch to strafe", &CombatPersonality::strafeAfterObserveChance, 0, 1,
        "様子見の後に横移動する確率（0～1）です。\n残りはそのまま追いかけます。"},
};

} // namespace toy::kit::character
