#pragma once
#include "KitStudio/GearPaths.h"

#include "KitCore/GameApplication.h"

namespace game_entry::StarRelayGear
{
inline constexpr auto& ProjectMount = toy::kit::GearPaths::Mount;
inline constexpr char DisplayName[] = "Star Relay Gear";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

class Application final : public toy::kit::GameApplication
{
public:
    Application();

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};
}
