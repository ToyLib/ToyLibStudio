#pragma once

#include "src/GameApp.h"
#include "KitStudio/StudioPaths.h"

namespace game_entry::OniTaiji
{
// Studio の一覧表示と仮想画面の設定。起動する Application は src/GameApp.h で定義する。
inline constexpr auto& ProjectMount = toy::kit::StudioPaths::Mount;
inline constexpr char DisplayName[] = "Oni Taiji";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 1;
}
