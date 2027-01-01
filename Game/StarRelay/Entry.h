#pragma once
// @project ToyKit

#include "KitCore/Application/GameApplication.h"

namespace game_entry::StarRelay
{
inline constexpr char DisplayName[] = "Star Relay";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

// ToyKit で作る StarRelay の入口です。
// 次に GameApp.cpp で、どのシーンから始まるかを見てみましょう。
class Application final : public toy::kit::GameApplication
{
public:
    Application();

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};
}
