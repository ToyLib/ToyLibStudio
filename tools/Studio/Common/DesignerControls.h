#pragma once

#include "Engine/Core/Application.h"
#include "Input/ToolShortcuts.h"
#include "GearEditor/EditorPanel.h"

namespace studio {

inline void UpdateControlsShortcut(toy::Application& app, toy::kit::gear::ImGuiSystem::PanelHandle& controls,
                                   auto openControls)
{
    if (!app.GetInputSystem()->State().Keyboard.Pressed(toy::shortcut::Editor.key))
    {
        return;
    }

    auto* gui = toy::kit::gear::ImGuiSystem::Get(app);
    if (!controls)
    {
        openControls();
    }
    else if (gui->HasEditorWindow())
    {
        // 別窓の × と同じく登録を解除し、編集データは Workspace に残す。
        controls.reset();
    }
    else
    {
        gui->ToggleEditorOverlay();
    }
}

} // namespace studio
