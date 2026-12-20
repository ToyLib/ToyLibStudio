#pragma once

namespace toy::kit::character {

//=============================================================================
// CharacterMotions
//  行動ごとに再生するクリップ ID。モデルのアニメーション構成に合わせて既定値を上書きする。
//  非戦闘 NPC が使うのは idle、wander、flee、chase の 4 種類。
//=============================================================================
struct CharacterMotions
{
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
};

// Character Designer、JSON、コード生成で同じ対応表を使う。key は JSON と C++ のメンバー名を兼ねる。
struct MotionBinding
{
    const char* key;
    const char* label;
    int CharacterMotions::* member;
    bool once { false };

    // 戦闘設定の有無だけで共通項目を絞る。NPC 固有の項目を含める場合は CharacterDesc::UsesMotion を使う。
    bool AppliesTo(bool hasCombat) const
    {
        return hasCombat || member == &CharacterMotions::idle || member == &CharacterMotions::flee;
    }
};

inline constexpr MotionBinding MotionBindings[] = {
    {"idle", "Idle", &CharacterMotions::idle},
    {"wander", "Wander", &CharacterMotions::wander},
    {"returnHome", "Return", &CharacterMotions::returnHome},
    {"alert", "Alert", &CharacterMotions::alert},
    {"flee", "Flee", &CharacterMotions::flee},
    {"observe", "Observe", &CharacterMotions::observe},
    {"chase", "Chase", &CharacterMotions::chase},
    {"attack", "Attack", &CharacterMotions::attack, true},
    {"retreat", "Retreat", &CharacterMotions::retreat},
    {"combatObserve", "Combat watch", &CharacterMotions::combatObserve},
    {"strafe", "Strafe", &CharacterMotions::strafe},
    {"hitReact", "Hit reaction", &CharacterMotions::hitReact, true},
    {"death", "Death", &CharacterMotions::death, true},
};

} // namespace toy::kit::character
