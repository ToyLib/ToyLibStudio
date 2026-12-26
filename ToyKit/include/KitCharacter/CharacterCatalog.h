#pragma once
#include "KitCore/DefinitionPaths.h"

#include "CharacterFile.h"
#include <map>
#include <functional>

namespace toy::kit::character {

// マウント相対の JSON パス、ファイル名と ID の一致、モデルの存在を検証し、失敗時は例外を投げる。
CharacterDesc ReadCharacterAsset(const DefinitionPaths& paths, const std::filesystem::path& relativePath);

// 一覧から生成対象を選ぶための情報。カタログのキーが ID で、name は表示用の名前。
struct CharacterEntry
{
    std::string name;
    CharacterRole role;
    std::filesystem::path path; // マウント相対
    bool hasCombat { false };
    CharacterDesc data;
};

// ID 順。メッシュやアニメーションの読み込みは生成時まで行わない。
using CharacterCatalog = std::map<std::string, CharacterEntry>;
CharacterCatalog ScanCharacters(const DefinitionPaths& paths,
    const std::function<void(const std::string&, const std::string&, const std::string&)>& onError = {});

} // namespace toy::kit::character
