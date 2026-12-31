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

} // namespace onitaiji::sound
