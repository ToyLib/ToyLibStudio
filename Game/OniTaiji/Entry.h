#pragma once

#include "src/GameApp.h"
#include "../ProjectData.h"

namespace game_entry::OniTaiji
{
// GameApplication のコンストラクタが Game/OniTaiji を渡し、ProjectData::Mount が
// その下の KitGear を作品定義のルートとして登録する。
inline constexpr auto& ProjectMount = game_entry::ProjectData::Mount;
// Studio の一覧表示と仮想画面の設定。
inline constexpr char DisplayName[] = "Oni Taiji";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 1;
}
