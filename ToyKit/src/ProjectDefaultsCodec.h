#pragma once

#include "json.hpp"

namespace toy::kit {
struct CharacterDesc;
struct HudLayoutDesc;
struct SceneAudioDesc;
struct SceneLayoutDesc;

namespace character {
CharacterDesc DecodeCharacterDefaults(const nlohmann::json& data);
nlohmann::json EncodeCharacterDefaults(const CharacterDesc& desc);
}

namespace detail {
HudLayoutDesc DecodeHudDefaults(const nlohmann::json& data);
nlohmann::json EncodeHudDefaults(const HudLayoutDesc& desc);
SceneLayoutDesc DecodeSceneLayout(const nlohmann::json& root);
nlohmann::json EncodeSceneAudio(const SceneAudioDesc& desc, bool includeDefaults = false);
SceneAudioDesc DecodeSceneAudio(const nlohmann::json& data);
}
} // namespace toy::kit
