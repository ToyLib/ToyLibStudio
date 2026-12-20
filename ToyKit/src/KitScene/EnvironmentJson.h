#pragma once

#include "KitScene/SceneEnvironment.h"
#include "Utils/JsonHelper.h"

namespace toy::kit::detail {

void ValidateEnvironment(const EnvironmentDesc& settings);

// 読み込み時と保存前の検証で同じ変換処理を使い、環境設定の受け入れ条件を揃える。
EnvironmentDesc DecodeEnvironment(const nlohmann::json& root);

// 保存用の JSON を組み立てる。保存先の選択とファイルへの書き込みは呼び出し側が行う。
nlohmann::json EncodeEnvironment(const EnvironmentDesc& settings);

} // namespace toy::kit::detail
