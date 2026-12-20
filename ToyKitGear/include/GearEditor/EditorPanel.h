#pragma once

#include "GearUI/ImGuiSystem.h"
#include <utility>

namespace toy::kit::gear {

// シーン編集と各 Designer は同じ外部ウィンドウを共有する。
inline ImGuiSystem::PanelHandle RegisterStudioPanel(ImGuiSystem& gui, std::string title,
                                                   ImGuiSystem::DrawPanel draw,
                                                   ImGuiSystem::DrawPanel close)
{
    gui.SetEditorWindowTitle("ToyKit Editor");
    return gui.RegisterEditorPanel(std::move(title), std::move(draw), std::move(close));
}

} // namespace toy::kit::gear
