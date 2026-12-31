#pragma once

#include "Camera/CameraManager.h"

namespace toy::kit::cutscene
{
// 復帰と中断を区別して呼び出し元に返し、終了済みの視点を待ち続けない。
inline CameraManager::ViewState UpdateView(CameraManager& camera, CameraManager::ViewID& id, float dt)
{
    const auto state = camera.UpdateTemporaryView(id, dt);
    if (state == CameraManager::ViewState::Restored || state == CameraManager::ViewState::Inactive)
    {
        id = 0;
    }
    return state;
}
}
