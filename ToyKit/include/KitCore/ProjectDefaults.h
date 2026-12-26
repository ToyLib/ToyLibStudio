#pragma once

#include "KitCharacter/CharacterDesc.h"
#include "KitScene/SceneAudioDesc.h"
#include "KitScene/EnvironmentDesc.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitUI/HUD/HudLayoutDesc.h"
#include <string>

namespace toy::kit {

class DefinitionPaths;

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

// 省略したセクションには Kit の既定値を使う。不正な入力は例外で通知する。
ProjectDefaults ParseProjectDefaults(const std::string& json);
// 定義ルートまたは Defaults.json がない作品では Kit 標準値を返す。
ProjectDefaults LoadProjectDefaults(const DefinitionPaths& paths);
std::string ProjectDefaultsJson(const ProjectDefaults& defaults = {});

} // namespace toy::kit
