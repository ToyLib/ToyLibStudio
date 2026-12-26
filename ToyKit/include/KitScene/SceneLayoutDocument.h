#pragma once

#include "KitScene/SceneLayoutDesc.h"

namespace toy::kit {
class DefinitionPaths;

SceneLayoutDesc ParseSceneLayout(const std::string& json);
std::string SceneLayoutJson(const SceneLayoutDesc& scene);

// ファイルから読み込んだ配置と、保存時に外部変更を検出するための情報。
struct SceneLayoutDocument
{
    SceneLayoutDesc desc;
    std::string path;
    std::string sourceJson { "{}" };
    bool isNew { false };
};

// 読み込み時と同じ検証を行い、外部で変更されていない場合だけ置き換える。
bool SaveSceneLayout(const DefinitionPaths& paths, const SceneLayoutDocument& document, const SceneLayoutDesc& scene);

std::optional<SceneLayoutDocument> ParseSceneLayoutDocument(const std::string& path, const std::string& json, std::string& error);
std::optional<SceneLayoutDocument> LoadSceneLayout(const std::string& path, std::string* error = nullptr);

} // namespace toy::kit
