#pragma once
#include "KitCore/DefinitionPaths.h"

#include "KitCharacter/CharacterDesc.h"
#include <filesystem>
#include <string_view>

namespace toy::kit::character {

// ゲームと Designer は同じ現行形式を読み込む。不正なデータは例外で通知する。
CharacterDesc ParseCharacter(const std::string& json);
CharacterDesc ReadCharacter(const std::filesystem::path& file);
void SaveCharacter(const DefinitionPaths& paths, const std::filesystem::path& directory, const CharacterDesc& character, const CharacterDesc* original = nullptr);

using MotionClips = std::map<std::string, int, std::less<>>;
// 標準キーに Player の指定を反映し、キャラクターごとの追加キーを合わせる。
MotionClips ResolveMotionClips(const CharacterDesc& data);
bool ValidCustomMotionKey(const std::string& key);
bool ValidMotions(const CharacterDesc& character, std::size_t clipCount);
bool ValidId(const std::string& id);
bool ValidSkillId(const std::string& id);
std::string CharacterJson(const CharacterDesc& character);

} // namespace toy::kit::character
