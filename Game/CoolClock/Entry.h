#pragma once

#include "KitCore/GameApplication.h"
#include "KitStudio/StudioPaths.h"

namespace game_entry::CoolClock
{
inline constexpr auto& ProjectMount = toy::kit::StudioPaths::Mount;
inline constexpr char DisplayName[] = "Cool Clock";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr bool VulkanOnly = true;
inline constexpr int ListPriority = 10;

// 時計のシーンを起動する GameApplication のエントリーポイント。
class Application final : public toy::kit::GameApplication
{
public:
    Application() : GameApplication("CoolClock", DisplayName, ProjectMount) {}

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};
}
