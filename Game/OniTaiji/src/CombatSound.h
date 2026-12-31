#pragma once

#include "KitCore/Audio.h"

namespace onitaiji::sound
{

// 会話中の合図は固定音、戦闘中の動作は発生位置から鳴らす。
struct Cue
{
    const char* path;
    float volume;

    void Play(toy::Application* app) const
    {
        toy::kit::PlaySE(app, toy::Mount::Definitions, path, {.volume = volume});
    }

    void PlayAt(toy::Application* app, const Vector3& position) const
    {
        if (app && app->GetAudioSystem())
        {
            app->GetAudioSystem()->PlaySE3D(toy::Mount::Definitions, path, position, {.volume = volume});
        }
    }
};

inline constexpr Cue kBark{"SE/Companion/InumaruBark.wav", .58f};
inline constexpr Cue kGrowl{"SE/Companion/InumaruGrowl.wav", .43f};
inline constexpr Cue kRush{"SE/Companion/InumaruRush.wav", .72f};
inline constexpr Cue kBirdCry{"SE/Companion/HisuiCry.wav", .48f};
inline constexpr Cue kWing{"SE/Companion/HisuiWing.wav", .52f};
inline constexpr Cue kFeather{"SE/Companion/HisuiFeather.wav", .45f};
inline constexpr Cue kMonkeyCry{"SE/Companion/SarukichiCry.wav", .4f};
inline constexpr Cue kStaff{"SE/Companion/SarukichiStaff.wav", .65f};
inline constexpr Cue kRoar{"SE/Enemy/OniRoar.wav", .65f};
inline constexpr Cue kSlam{"SE/Enemy/OniSlam.wav", .8f};
inline constexpr Cue kShadowSpawn{"SE/Enemy/ShadowSpawn.wav", .52f};
inline constexpr Cue kShadowRevive{"SE/Enemy/ShadowRevive.wav", .64f};
inline constexpr Cue kShadowVanish{"SE/Enemy/ShadowVanish.wav", .46f};
inline constexpr Cue kDefeat{"SE/Enemy/EnemyDefeat.wav", .42f};
inline constexpr Cue kBossDefeat{"SE/Enemy/BossDefeat.wav", .75f};
inline constexpr Cue kDamage{"SE/Battle/PlayerDamage.wav", .65f};

} // namespace onitaiji::sound
