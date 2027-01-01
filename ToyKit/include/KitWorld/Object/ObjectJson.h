#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Object/ObjectAsset.h"
#include <filesystem>

namespace toy::kit {
ObjectDesc ParseObject(const std::string& json);
ObjectAsset ResolveObject(const std::map<std::string, ParticleEffectDesc>& catalog, ObjectDesc desc);
std::string ObjectJson(const ObjectDesc& object);
ObjectDesc ReadProjectObject(const DefinitionPaths& paths, const std::filesystem::path& file);
ObjectDesc ReadObject(const std::filesystem::path& file);

// 新規作成時は original を省略する。更新時は読み込み直後の ObjectDesc を渡し、
// 編集中にファイルが変更されていないか確認する。ファイル名の拡張子を除いた部分は ID に揃える。
void SaveObject(const DefinitionPaths& paths, const std::filesystem::path& file, const ObjectDesc& object, const ObjectDesc* original = nullptr);

} // namespace toy::kit
