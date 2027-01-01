#pragma once
#include <set>
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Capture/SceneCaptureDesc.h"
#include <filesystem>

namespace toy::kit {
std::set<std::string> ListCaptureIds(const DefinitionPaths& paths);
class DefinitionPaths;

SceneCaptureDesc ParseCapture(const std::string& json);
// 作品の定義が存在しない場合だけ標準プリセットを使う。
SceneCaptureDesc LoadCapture(const DefinitionPaths& paths, const std::string& id);
std::string CaptureJson(const SceneCaptureDesc& data);
SceneCaptureDesc ReadCapture(const std::filesystem::path& file);
// 新規作成時は original を省略する。更新時は読み込み直後の SceneCaptureDesc を渡す。
// ファイル名から拡張子を除いた部分と data.id は一致させる。
void SaveCapture(const DefinitionPaths& paths, const std::filesystem::path& file, const SceneCaptureDesc& data,
                 const SceneCaptureDesc* original = nullptr);

} // namespace toy::kit
