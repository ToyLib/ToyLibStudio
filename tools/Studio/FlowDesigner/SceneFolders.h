#pragma once

#include "Common/Project.h"
#include "KitCore/FlowDefinition.h"
#include <ranges>

namespace flow_designer {
struct SceneFolders
{
    std::vector<std::string> ids;

    void Refresh(const std::filesystem::path& game)
    {
        using toy::kit::StudioPaths;
        namespace fs = std::filesystem;
        const auto dir = StudioPaths(game).Directory(StudioPaths::Scenes);
        std::vector<std::string> found;
        if (fs::exists(dir))
        {
            for (const auto& entry : fs::directory_iterator(dir))
            {
                auto id = studio::Utf8(entry.path().filename());
                if (StudioPaths::ValidId(id) && !entry.is_symlink() && entry.is_directory())
                {
                    found.push_back(std::move(id));
                }
            }
        }
        std::sort(found.begin(), found.end());
        ids = std::move(found);
    }

    auto Candidates(const toy::kit::FlowDefinition& flow) const
    {
        return ids | std::views::filter([&flow](const auto& id) { return !flow.scenes.contains(id); });
    }
};
}
