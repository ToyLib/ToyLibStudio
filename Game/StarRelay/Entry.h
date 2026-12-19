#pragma once

#include "KitCore/GameApplication.h"

namespace game_entry::StarRelay
{
inline constexpr char DisplayName[] = "Star Relay";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

// Studio 版の入口です。GameApplication にプロジェクト名を渡すと、対応する Studio フォルダを使えます。
// 次に GameApp.cpp で、どのシーンから始まるかを見てみましょう。
class Application final : public toy::kit::GameApplication
{
public:
    Application() : GameApplication("StarRelay", DisplayName) {}

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};
}
