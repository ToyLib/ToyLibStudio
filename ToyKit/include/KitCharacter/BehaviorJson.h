#pragma once

#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit::runtime {

std::string ReadLuaSource(const std::filesystem::path& file);
BehaviorDeclaration ParseBehaviorDeclaration(const std::string& source);
BehaviorDeclaration LoadBehaviorDeclaration(const std::filesystem::path& file);
std::string BehaviorDeclarationJson(const BehaviorDeclaration& declaration);
// 外部で変更された他の項目を保持し、アクション一覧だけを更新する。
std::string UpdateBehaviorActions(const std::string& source, const std::string& expectedId,
                                  const std::vector<std::string>& original,
                                  const std::vector<std::string>& actions);

// 制作用の API 一覧と Lua 補完情報。実行時の登録には生成ファイルを使わない。
std::string CharacterAPIJson(const CharacterRegistry& registry, const std::string& game);
std::string BehaviorLuaAnnotations(const CharacterRegistry& registry);

} // namespace toy::kit::runtime
