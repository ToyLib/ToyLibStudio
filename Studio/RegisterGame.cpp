#include "Launcher/Launcher.h"
#include "KitStudio/StudioPaths.h"
#include "GameFactories.h" // ビルド時に Game、Sandbox、tools/Studio の Entry.h から生成する一覧

namespace {
const char* StudioBadge(std::string_view id)
{
    std::error_code ec;
    const auto item = std::find_if(games.begin(), games.end(), [id](const auto& game) { return game.id == id; });
    if (item == games.end() || !item->setup)
    {
        return nullptr;
    }
    const auto root = item->ProjectDirectory() / toy::kit::StudioPaths::Root;
    return std::filesystem::is_directory(root, ec) ? "Studio" : nullptr;
}
}

TOYLIB_REGISTER_LAUNCHER(games, "ToyLib Game Launcher", StudioBadge)
