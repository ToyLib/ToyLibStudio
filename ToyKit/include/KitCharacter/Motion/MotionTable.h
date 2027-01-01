#pragma once

#include <map>
#include <optional>
#include <string>
#include <iterator>

namespace toy::kit {

// 代替先を先に置く。解決順は下の定義表で検証する。
enum class MotionKey
{
    Idle,
    BattleIdle,
    Walk,
    Run,
    Jump,
    Wander,
    ReturnHome,
    Alert,
    Flee,
    Observe,
    Chase,
    Attack,
    Retreat,
    CombatObserve,
    Strafe,
    LockOnMove,
    HitReact,
    Death,
    Cast,
    Shoot,
    ProjectileAttack,
    TakeOff,
    Glide,
    Hover,
    Land,
    Count
};

// 編集時の未設定とクリップ番号 0 を区別する。
struct MotionTable
{
    bool operator==(const MotionTable&) const = default;
    std::optional<int> idle{};
    std::optional<int> battleIdle{};
    std::optional<int> walk{};
    std::optional<int> run{};
    std::optional<int> jump{};
    std::optional<int> wander{};
    std::optional<int> returnHome{};
    std::optional<int> alert{};
    std::optional<int> flee{};
    std::optional<int> observe{};
    std::optional<int> chase{};
    std::optional<int> attack{};
    std::optional<int> retreat{};
    std::optional<int> combatObserve{};
    std::optional<int> strafe{};
    std::optional<int> lockOnMove{};
    std::optional<int> hitReact{};
    std::optional<int> death{};
    std::optional<int> cast{};
    std::optional<int> shoot{};
    std::optional<int> projectileAttack{};
    std::optional<int> takeOff{};
    std::optional<int> glide{};
    std::optional<int> hover{};
    std::optional<int> land{};
    std::map<std::string, int> custom{};
};

// 登録時に解決した標準キー。未使用かつ代替先のない項目は -1。
struct ResolvedMotions
{
    int idle{-1};
    int battleIdle{-1};
    int walk{-1};
    int run{-1};
    int jump{-1};
    int wander{-1};
    int returnHome{-1};
    int alert{-1};
    int flee{-1};
    int observe{-1};
    int chase{-1};
    int attack{-1};
    int retreat{-1};
    int combatObserve{-1};
    int strafe{-1};
    int lockOnMove{-1};
    int hitReact{-1};
    int death{-1};
    int cast{-1};
    int shoot{-1};
    int projectileAttack{-1};
    int takeOff{-1};
    int glide{-1};
    int hover{-1};
    int land{-1};

    int GroundClip(bool moving, bool locked) const
    {
        if (moving)
        {
            return locked ? lockOnMove : run;
        }
        return locked ? battleIdle : idle;
    }
};

namespace character {

struct MotionBinding
{
    MotionKey id;
    const char* key;
    const char* label;
    const char* category;
    std::optional<int> MotionTable::* setting;
    int ResolvedMotions::* member;
    MotionKey fallback{MotionKey::Count};
    bool once{};
    const char* alias{};
};

inline constexpr MotionBinding MotionBindings[] = {
    {MotionKey::Idle, "idle", "Idle", "Basic", &MotionTable::idle, &ResolvedMotions::idle,
     MotionKey::Count, false, "Stand"},
    {MotionKey::BattleIdle, "battleIdle", "Battle idle", "Basic", &MotionTable::battleIdle, &ResolvedMotions::battleIdle,
     MotionKey::Idle, false},
    {MotionKey::Walk, "walk", "Walk", "Basic", &MotionTable::walk, &ResolvedMotions::walk,
     MotionKey::Count, false},
    {MotionKey::Run, "run", "Run", "Basic", &MotionTable::run, &ResolvedMotions::run,
     MotionKey::Count, false, "Walk"},
    {MotionKey::Jump, "jump", "Jump", "Basic", &MotionTable::jump, &ResolvedMotions::jump,
     MotionKey::Idle, true},
    {MotionKey::Wander, "wander", "Wander", "AI", &MotionTable::wander, &ResolvedMotions::wander,
     MotionKey::Walk, false},
    {MotionKey::ReturnHome, "returnHome", "Return", "AI", &MotionTable::returnHome, &ResolvedMotions::returnHome,
     MotionKey::Walk, false},
    {MotionKey::Alert, "alert", "Alert", "AI", &MotionTable::alert, &ResolvedMotions::alert,
     MotionKey::Idle, false},
    {MotionKey::Flee, "flee", "Flee", "AI", &MotionTable::flee, &ResolvedMotions::flee,
     MotionKey::Run, false},
    {MotionKey::Observe, "observe", "Observe", "AI", &MotionTable::observe, &ResolvedMotions::observe,
     MotionKey::Idle, false},
    {MotionKey::Chase, "chase", "Chase", "AI", &MotionTable::chase, &ResolvedMotions::chase,
     MotionKey::Run, false},
    {MotionKey::Attack, "attack", "Attack", "Combat", &MotionTable::attack, &ResolvedMotions::attack,
     MotionKey::Count, true, "Slash"},
    {MotionKey::Retreat, "retreat", "Retreat", "AI", &MotionTable::retreat, &ResolvedMotions::retreat,
     MotionKey::Run, false},
    {MotionKey::CombatObserve, "combatObserve", "Combat watch", "AI", &MotionTable::combatObserve, &ResolvedMotions::combatObserve,
     MotionKey::BattleIdle, false},
    {MotionKey::Strafe, "strafe", "Strafe", "AI", &MotionTable::strafe, &ResolvedMotions::strafe,
     MotionKey::Run, false},
    {MotionKey::LockOnMove, "lockOnMove", "Lock-on move", "Basic", &MotionTable::lockOnMove, &ResolvedMotions::lockOnMove,
     MotionKey::Strafe, false, "WalkSS"},
    {MotionKey::HitReact, "hitReact", "Hit reaction", "Combat", &MotionTable::hitReact, &ResolvedMotions::hitReact,
     MotionKey::Count, true, "Hit1"},
    {MotionKey::Death, "death", "Death", "Combat", &MotionTable::death, &ResolvedMotions::death,
     MotionKey::Count, true, "Dead"},
    {MotionKey::Cast, "cast", "Cast", "Skill", &MotionTable::cast, &ResolvedMotions::cast,
     MotionKey::Count, true},
    {MotionKey::Shoot, "shoot", "Shoot", "Skill", &MotionTable::shoot, &ResolvedMotions::shoot,
     MotionKey::Count, true},
    {MotionKey::ProjectileAttack, "projectileAttack", "Projectile attack", "Skill", &MotionTable::projectileAttack, &ResolvedMotions::projectileAttack,
     MotionKey::Count, true},
    {MotionKey::TakeOff, "takeOff", "Take off", "Flight", &MotionTable::takeOff, &ResolvedMotions::takeOff,
     MotionKey::Count, true},
    {MotionKey::Glide, "glide", "Glide", "Flight", &MotionTable::glide, &ResolvedMotions::glide,
     MotionKey::Count, false},
    {MotionKey::Hover, "hover", "Hover", "Flight", &MotionTable::hover, &ResolvedMotions::hover,
     MotionKey::Count, false},
    {MotionKey::Land, "land", "Land", "Flight", &MotionTable::land, &ResolvedMotions::land,
     MotionKey::Count, true},
};

static_assert([]()
{
    if (std::size(MotionBindings) != static_cast<std::size_t>(MotionKey::Count))
    {
        return false;
    }
    for (std::size_t i = 0; i < std::size(MotionBindings); ++i)
    {
        const auto& binding = MotionBindings[i];
        if (binding.id != static_cast<MotionKey>(i) ||
            (binding.fallback != MotionKey::Count && binding.fallback >= binding.id))
        {
            return false;
        }
    }
    return true;
}());

inline ResolvedMotions ResolveMotions(const MotionTable& table)
{
    ResolvedMotions clips;
    for (const auto& binding : MotionBindings)
    {
        if (const auto clip = table.*binding.setting)
        {
            clips.*binding.member = *clip;
        }
        else if (binding.fallback != MotionKey::Count)
        {
            const auto& source = MotionBindings[static_cast<std::size_t>(binding.fallback)];
            clips.*binding.member = clips.*source.member;
        }
    }
    return clips;
}

} // namespace character
} // namespace toy::kit
