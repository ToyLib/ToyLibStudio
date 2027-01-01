#pragma once

#include "KitScene/Layout/SceneLayoutDesc.h"

namespace toy::kit::detail {

// 入力経路に依存しない検証。失敗時は location に対象を残し、invalid_argument を送出する。
void ValidatePrimitive(const PrimitiveDesc& p, const Vector3& position, const Quaternion& q, float scale);
void ValidateSceneLayout(const SceneLayoutDesc& scene, std::string& location);
void ValidateSpawners(const std::vector<SpawnerDesc>& spawners, std::string& location);

} // namespace toy::kit::detail
