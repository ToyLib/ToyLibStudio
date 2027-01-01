#pragma once

#include "KitCharacter/Definition/CharacterDesc.h"
#include "KitScene/Audio/SceneAudioDesc.h"
#include "KitScene/Environment/EnvironmentDesc.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "KitUI/HUD/HudLayoutDesc.h"

namespace toy::kit {

// 作品ごとに保持し、シーンやキャラクターを定義する前に必要な Desc をコピーする。
struct ProjectDefaults
{
    CharacterDesc character;
    EnvironmentDesc environment;
    SceneLayoutDesc layout;
    SceneAudioDesc audio;
    HudLayoutDesc hud;

    bool operator==(const ProjectDefaults&) const = default;
};

} // namespace toy::kit
