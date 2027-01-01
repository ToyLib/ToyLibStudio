#pragma once

#include <optional>

namespace toy::kit {

//=============================================================================
// PlayerMotionDesc
//  プレイヤーの動作ごとに、再生するアニメーションのクリップ ID を保持する。
//=============================================================================
struct PlayerMotionDesc
{
    bool operator==(const PlayerMotionDesc&) const = default;
    std::optional<int> idle;
    std::optional<int> battleIdle{};
    std::optional<int> run;
    std::optional<int> jump;
    std::optional<int> lockOnMove;
    std::optional<int> attack;
    std::optional<int> hitReact;
    std::optional<int> death;
};

// 共通モーションと操作用の上書きから解決した再生用クリップ。
struct PlayerMotions
{
    int idle{};
    int battleIdle{};
    int run{};
    int jump{};
    int lockOnMove{};
    int attack{};
    int hitReact{};
    int death{};

    int GroundClip(bool moving, bool locked) const
    {
        if (moving)
        {
            return locked ? lockOnMove : run;
        }
        return locked ? battleIdle : idle;
    }
};

//=============================================================================
// PlayerControlDesc
//  プレイヤー専用の設定。MakePlayerCreateInfo でロックオンとカメラの設定を本体に渡す。
//=============================================================================
struct PlayerControlDesc
{
    bool operator==(const PlayerControlDesc&) const = default;
    PlayerMotionDesc motions;
    std::optional<bool> lockOn; // 未指定時は近接攻撃の有無に追従する。
    float breakDistance{35.0f};  // この距離を超えるとロックを即時解除
    float lostGraceSec{0.7f};    // 対象を見失ってから解除するまでの猶予（秒）

    // カメラの壁判定は個別に指定できる。既定では周回カメラだけで有効にする。
    bool orbitWallCollision{true};
    bool followWallCollision{};
    float orbitDistanceScale{1.f};
    float followDistance{10.f};
    float followHeight{4.f};
    float followTargetDistance{10.f};
    bool inheritFollowView{true};
};

} // namespace toy::kit

namespace toy::kit::character {

// 設定キー、上書き値、解決後のクリップを同じ表で扱う。
struct PlayerMotionBinding
{
    const char* key;
    const char* label;
    std::optional<int> PlayerMotionDesc::* setting;
    int PlayerMotions::* member;
    bool once{};
    const char* alias{};
};

inline constexpr PlayerMotionBinding PlayerMotionBindings[] = {
    {"idle", "Idle", &PlayerMotionDesc::idle, &PlayerMotions::idle, false, "Stand"},
    {"battleIdle", "Battle idle", &PlayerMotionDesc::battleIdle, &PlayerMotions::battleIdle},
    {"run", "Run", &PlayerMotionDesc::run, &PlayerMotions::run, false, "Walk"},
    {"jump", "Jump", &PlayerMotionDesc::jump, &PlayerMotions::jump, true},
    {"lockOnMove", "Lock-on move", &PlayerMotionDesc::lockOnMove, &PlayerMotions::lockOnMove, false, "WalkSS"},
    {"attack", "Attack", &PlayerMotionDesc::attack, &PlayerMotions::attack, true, "Slash"},
    {"hitReact", "Hit reaction", &PlayerMotionDesc::hitReact, &PlayerMotions::hitReact, true, "Hit1"},
    {"death", "Death", &PlayerMotionDesc::death, &PlayerMotions::death, true, "Dead"},
};

} // namespace toy::kit::character
