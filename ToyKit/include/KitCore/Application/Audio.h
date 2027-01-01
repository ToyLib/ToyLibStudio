#pragma once
#include "Engine/Core/Application.h"
#include "Audio/AudioSystem.h"

namespace toy::kit {
// シーンの単発音に使う。アプリや音声システムがない場合は何も再生しない。
inline void PlaySE(toy::Application* app, const std::string& mount, const std::string& path, SoundParams params = {})
{
    if (app && app->GetAudioSystem())
    {
        app->GetAudioSystem()->PlaySE(mount, path, params);
    }
}

inline void PlaySE3D(toy::Application* app, const std::string& mount, const std::string& path,
                     const Vector3& position, SoundParams params = {})
{
    if (app && app->GetAudioSystem())
    {
        app->GetAudioSystem()->PlaySE3D(mount, path, position, params);
    }
}
} // namespace toy::kit
