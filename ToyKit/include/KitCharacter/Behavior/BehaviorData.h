#pragma once

#include <string>
#include <map>
#include <vector>

#include "KitCharacter/Behavior/CombatSettings.h"

namespace toy::kit::character {

// State の設定を Action と共有する。再生クリップは CharacterDesc::motions が保持する。
struct FleeSettings
{
    float loseDistance{30.f};
    float moveSpeed{6.f};
    float stopRange{4.f};
    float fleeDurationMin{1.f};
    float fleeDurationMax{2.5f};
    float observeDurationMin{.5f};
    float observeDurationMax{2.f};
    float resumeFleeDistance{10.f};
};

// 追従の開始と停止、戦闘を切り上げてから合流するまでの距離をそれぞれ指定する。
struct CompanionDesc
{
    float followDistance{4.f};
    float stopDistance{2.f};
    float maxLeaderDistance{20.f};
    float returnDistance{4.f};
};

using BehaviorArgs = std::map<std::string, float>;

using ActionBindings = std::map<std::string, std::string>;

struct StateDefinition
{
    bool operator==(const StateDefinition&) const = default;
    std::string id;
    std::string behavior;
    std::string script;
    BehaviorArgs parameters;
    std::string implementation{"C++"};
    std::string parameterSchema{}; // Empty means use the assigned Behavior's declaration.
    ActionBindings actionBindings{};
    std::map<std::string, std::string> signalBindings{};
};

struct AgentSettings
{
    bool operator==(const AgentSettings&) const = default;
    TargetingDesc targeting;
    float detectionDistance{37.5f};
};

// プレイ範囲の中心から外へ歩く。クリップはキャラクターの wander を使う。
struct ExitStageDesc
{
    float distance{5.f};
    float speed{2.f};
    float fadeSec{1.f};
    float timeoutSec{5.f};
};

// 状態に入るときに構築し、要求の処理中だけアクションに読み取り専用で渡す。
struct StateTuning
{
    CombatPersonality combat;
    float disengageDistance{37.5f};
    float fleeSpeed{FleeSettings{}.moveSpeed};
    float followSpeed{8.f};
    ExitStageDesc exitStage;
};

// JSON とスライダーが同じ項目と範囲を使うようにする。
// クリップ番号は MotionTable を正とし、ここでは行動の調整値だけを扱う。
template<class T>
struct BehaviorParameter
{
    const char* key;
    const char* label;
    float T::* member;
    float min;
    float max;
    const char* help; // Behavior Designer のツールチップに表示する説明
};

inline constexpr BehaviorParameter<ExitStageDesc> ExitStageParameters[] = {
    {"distance", "Exit distance", &ExitStageDesc::distance, 0, 500, "退場前に歩く距離です。"},
    {"speed", "Exit speed", &ExitStageDesc::speed, .1f, 50, "ステージの外側へ歩く速度です。"},
    {"fadeSec", "Exit fade (s)", &ExitStageDesc::fadeSec, 0, 30, "歩行後にフェードアウトする秒数です。"},
    {"timeoutSec", "Exit timeout (s)", &ExitStageDesc::timeoutSec, .1f, 120, "壁や境界で進めない場合も、この秒数でフェードを開始します。"}
};

inline constexpr BehaviorParameter<FleeSettings> FleeParameters[] = {
    {"moveSpeed", "Flee speed", &FleeSettings::moveSpeed, .1f, 20,
        "逃げるときの移動速度です。"},
    {"loseDistance", "Lose distance", &FleeSettings::loseDistance, 1, 120,
        "相手がこれより離れると見失います。"},
    {"stopRange", "Stop range", &FleeSettings::stopRange, 0, 25,
        "相手がこの距離以内まで来ると、逃げずに立ち止まります。0 で無効です。"},
    {"resumeFleeDistance", "Resume distance", &FleeSettings::resumeFleeDistance, 0, 60,
        "相手がこの距離以内にいると、すぐに逃げます。\n様子見の後も、この距離以内ならまた逃げます。"},
    {"fleeDurationMin", "Flee min (s)", &FleeSettings::fleeDurationMin, .1f, 10,
        "1回の逃走を続ける時間の下限（秒）です。"},
    {"fleeDurationMax", "Flee max (s)", &FleeSettings::fleeDurationMax, .1f, 10,
        "1回の逃走を続ける時間の上限（秒）です。"},
    {"observeDurationMin", "Watch min (s)", &FleeSettings::observeDurationMin, .1f, 10,
        "逃げた後に様子を見る時間の下限（秒）です。"},
    {"observeDurationMax", "Watch max (s)", &FleeSettings::observeDurationMax, .1f, 10,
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
