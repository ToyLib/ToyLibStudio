#pragma once
#include <map>
#include <string>

namespace toy::kit {

//=============================================================================
// MotionDesc
//  行動ごとに再生するクリップ ID。モデルのアニメーション構成に合わせて既定値を上書きする。
//  非戦闘 NPC が使うのは idle、wander、flee、chase の 4 種類。
//=============================================================================
struct MotionDesc
{
    bool operator==(const MotionDesc&) const = default;
    int idle          { 3 };
    int wander        { 10 };
    int returnHome    { 10 };
    int alert         { 3 };
    int flee          { 9 };
    int observe       { 3 };
    int chase         { 9 };
    int attack        { 8 };
    int retreat       { 9 };
    int combatObserve { 3 };
    int strafe        { 10 };
    int hitReact      { 2 };
    int death         { 0 };
    // PlayMotion 用の追加キー。標準の割り当てと同様にモデルごとのクリップ番号を保存する。
    std::map<std::string, int> custom{};
};

} // namespace toy::kit

namespace toy::kit::character {

// Character Designer と JSON で共通のクリップ対応表。
struct MotionBinding
{
    const char* key;
    const char* label;
    int MotionDesc::* member;
    bool once { false };

    // 戦闘設定の有無だけで共通項目を絞る。NPC 固有の項目を含める場合は CharacterDesc::UsesMotion を使う。
    bool AppliesTo(bool hasCombat) const
    {
        return hasCombat || member == &MotionDesc::idle || member == &MotionDesc::flee;
    }
};

inline constexpr MotionBinding MotionBindings[] = {
    {"idle", "Idle", &MotionDesc::idle},
    {"wander", "Wander", &MotionDesc::wander},
    {"returnHome", "Return", &MotionDesc::returnHome},
    {"alert", "Alert", &MotionDesc::alert},
    {"flee", "Flee", &MotionDesc::flee},
    {"observe", "Observe", &MotionDesc::observe},
    {"chase", "Chase", &MotionDesc::chase},
    {"attack", "Attack", &MotionDesc::attack, true},
    {"retreat", "Retreat", &MotionDesc::retreat},
    {"combatObserve", "Combat watch", &MotionDesc::combatObserve},
    {"strafe", "Strafe", &MotionDesc::strafe},
    {"hitReact", "Hit reaction", &MotionDesc::hitReact, true},
    {"death", "Death", &MotionDesc::death, true},
};

} // namespace toy::kit::character
