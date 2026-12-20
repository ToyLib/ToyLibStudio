#pragma once
#include <filesystem>

namespace toy::launcher {
// One-shot selection handed to the next Studio tool by the launcher.
struct AssetLaunch
{
    std::filesystem::path game;
    std::filesystem::path logical;
    static AssetLaunch& Current()
    {
        static AssetLaunch selection;
        return selection;
    }
};
}
