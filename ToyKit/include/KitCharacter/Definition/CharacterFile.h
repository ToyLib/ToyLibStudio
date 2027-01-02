#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "Animation/AnimationPlayer.h"

#include "KitCharacter/Definition/CharacterDesc.h"
#include <algorithm>
#include <filesystem>
#include <functional>
#include <string_view>

namespace toy::kit::character {

// ゲームと Designer は同じ現行形式を読み込む。不正なデータは例外で通知する。
CharacterDesc ParseCharacter(const std::string& json);
CharacterDesc ReadCharacter(const std::filesystem::path& file);
// プロジェクト全体から、購読元に指定できる定義と配置を列挙する。
std::vector<SlotSource> ReadSlotSources(const DefinitionPaths& paths);
void ValidateSlotSources(const CharacterDesc& data, const std::function<bool(const SlotSource&)>& exists);
inline void ValidateSlotSources(const CharacterDesc& data, const std::vector<SlotSource>& sources)
{
    ValidateSlotSources(data, [&](const SlotSource& source) {
        return std::ranges::find(sources, source) != sources.end();
    });
}
void SaveCharacter(const DefinitionPaths& paths, const std::filesystem::path& directory, const CharacterDesc& character, const CharacterDesc* original = nullptr);

using MotionClips = std::map<std::string, int, std::less<>>;
// 標準キーの代替先を解決し、キャラクターごとの追加キーを合わせる。
MotionClips ResolveMotionClips(const CharacterDesc& data);
std::map<int, float> ResolveMotionSpeeds(const CharacterDesc& data);
std::vector<toy::AnimationTransition> ResolveMotionTransitions(const CharacterDesc& data);
bool ValidCustomMotionKey(const std::string& key);
bool ValidMotions(const CharacterDesc& character, std::size_t clipCount);
bool ValidId(const std::string& id);
bool ValidSkillId(const std::string& id);
std::string CharacterJson(const CharacterDesc& character);

} // namespace toy::kit::character
