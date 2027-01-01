#pragma once

#include "KitScenario/ScenarioCatalog.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include <optional>

namespace toy::kit {

// シーンごとに保持する定義。接地補正などは layout にだけ反映し、編集原本を維持する。
struct SceneDefinitions
{
    ScenarioCatalog scenarios;
    std::optional<SceneLayoutDesc> layout;
    bool newLayout{};
    std::string layoutPath, layoutError;
    SpawnDifficultyDesc difficulty;
};

} // namespace toy::kit
