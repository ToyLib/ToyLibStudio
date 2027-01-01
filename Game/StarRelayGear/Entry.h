#pragma once
#include "../ProjectData.h"

#include "KitCore/Application/GameApplication.h"

namespace game_entry::StarRelayGear
{
// ランチャーとゲームの両方がこの関数を使い、KitGear フォルダから編集済みのデータを読み込めるようにします。
inline constexpr auto& ProjectMount = game_entry::ProjectData::Mount;
inline constexpr char DisplayName[] = "Star Relay Gear";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

// GameApp.cpp の ConfigureGame で登録したシーンを KitGear/GameFlow.json から開きます。
class Application final : public toy::kit::GameApplication
{
public:
    Application();

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};
}
