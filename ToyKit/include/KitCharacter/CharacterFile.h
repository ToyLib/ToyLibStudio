#pragma once

#include "KitCharacter/CharacterDesc.h"
#include <filesystem>
#include <string_view>

namespace toy::kit::character {

// ゲームと Designer は同じ現行形式を読み込む。不正なデータは例外で通知する。
CharacterDesc ParseCharacter(const std::string& json);
CharacterDesc ReadCharacter(const std::filesystem::path& file);
void SaveCharacter(const std::filesystem::path& directory, const CharacterDesc& character, const CharacterDesc* original = nullptr);

using MotionClips = std::map<std::string, int, std::less<>>;
// 標準キーに Player の指定を反映し、キャラクターごとの追加キーを合わせる。
MotionClips ResolveMotionClips(const CharacterDesc& data);
bool ValidCustomMotionKey(const std::string& key);
bool ValidMotions(const CharacterDesc& character, std::size_t clipCount);
inline constexpr char BehaviorDirectory[] = "KitGear/Scripts/Behaviors";
inline constexpr std::string_view GameBehaviorPrefix = "Behaviors/";
inline bool ValidBehaviorScriptName(std::string_view script)
{
    if (script.starts_with(GameBehaviorPrefix))
    {
        script.remove_prefix(GameBehaviorPrefix.size());
    }
    return script.ends_with(".lua") && script.front() != '.' &&
           script.find_first_of("/\\:") == std::string::npos && script.find('\0') == std::string::npos;
}

// Behaviors/ はゲームの Scripts 基準。Designer の単一ファイル名は Studio 側に限定する。
std::filesystem::path BehaviorScriptPath(const std::filesystem::path& game, const std::string& script);
bool ValidId(const std::string& id);
bool ValidSkillId(const std::string& id);
std::string CharacterJson(const CharacterDesc& character);

} // namespace toy::kit::character
