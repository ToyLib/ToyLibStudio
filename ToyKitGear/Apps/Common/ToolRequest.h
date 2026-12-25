#pragma once
#include <algorithm>
#include "Common/Project.h"
#include <span>
#include <stdexcept>

namespace studio {
struct ToolRequest
{
    fs::path game, logical, gameApp;

    static ToolRequest Parse(std::span<const char* const> args, fs::path root)
    {
        ToolRequest request;
        std::string id, scene;
        for (size_t i = 0; i < args.size(); ++i)
        {
            std::string_view key = args[i];
            if (!key.starts_with("--")) continue;
            if (++i == args.size() || std::string_view(args[i]).starts_with("--"))
                throw std::invalid_argument("Missing value for " + std::string(key));
            if (key == "--game") id = args[i];
            else if (key == "--root") root = fs::path(reinterpret_cast<const char8_t*>(args[i]));
            else if (key == "--asset") request.logical = fs::path(reinterpret_cast<const char8_t*>(args[i]));
            else if (key == "--game-app") request.gameApp = fs::path(reinterpret_cast<const char8_t*>(args[i]));
            else if (key == "--scene") scene = args[i];
            else throw std::invalid_argument("Unknown option " + std::string(key));
        }
        if (!fs::is_directory(root / "ToyLib/Settings") || !fs::is_directory(root / "Game"))
            throw std::invalid_argument("Invalid project root: " + Utf8(root));
        fs::current_path(root);
        if (!id.empty())
        {
            for (const auto& folder : FindGames())
                if (Utf8(folder.filename()) == id)
                {
                    if (!request.game.empty()) throw std::invalid_argument("Ambiguous game: " + id);
                    request.game = folder;
                }
            if (request.game.empty()) throw std::invalid_argument("Unknown game: " + id);
        }
        if (!scene.empty())
        {
            if (!toy::kit::GearPaths::ValidId(scene) || !request.logical.empty())
                throw std::invalid_argument("Invalid scene selection");
            request.logical = toy::kit::GearPaths::Scene(scene) / "Phases.json";
        }
        const auto& path = request.logical;
        if (!path.empty())
        {
            if (request.game.empty() || path.has_root_path() || *path.begin() != "KitGear" ||
                std::find(path.begin(), path.end(), "..") != path.end())
                throw std::invalid_argument("Expected --game ID --asset KitGear/...");
            auto resolved = Project{request.game}.Paths().Resolve(path);
            auto relative = fs::relative(resolved, request.game);
            const bool newPhases = !scene.empty() && fs::is_directory(resolved.parent_path()) &&
                                   !fs::exists(resolved) && !fs::is_symlink(resolved);
            if (relative.empty() || *relative.begin() == ".." || (!newPhases && !fs::is_regular_file(resolved)))
                throw std::invalid_argument("Invalid asset: " + Utf8(path));
        }
        return request;
    }
};
}
