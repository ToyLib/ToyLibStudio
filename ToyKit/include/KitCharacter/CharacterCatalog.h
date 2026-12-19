#pragma once

#include "CharacterFile.h"
#include <map>

namespace toy::kit::character {

// マウント相対の JSON パス、ファイル名と ID の一致、モデルの存在を検証し、失敗時は例外を投げる。
CharacterData ReadCharacterAsset(const std::filesystem::path& assets, const std::filesystem::path& relativePath);

// 一覧から生成対象を選ぶための情報。カタログのキーが ID で、name は表示用の名前。
struct CharacterEntry
{
    std::string name;
    CharacterRole role;
    std::filesystem::path path; // マウント相対
    bool hasCombat { false };
    bool hasDefinition = false;
};

// ID 順。メッシュやアニメーションの読み込みは生成時まで行わない。
using CharacterCatalog = std::map<std::string, CharacterEntry>;
CharacterCatalog ScanCharacters(const std::filesystem::path& assets);

} // namespace toy::kit::character
