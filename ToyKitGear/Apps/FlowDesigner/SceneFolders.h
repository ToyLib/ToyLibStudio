#pragma once

#include "Common/Project.h"
#include "KitCore/FlowProject.h"
#include <ranges>

namespace flow_designer {
struct SceneFolders
{
    std::vector<std::string> ids;

    void Refresh(const std::filesystem::path& game)
    {
        ids = toy::kit::ListFlowScenes(game);
    }

    auto Candidates(const toy::kit::FlowDefinition& flow) const
    {
        return ids | std::views::filter([&flow](const auto& id) { return flow.CanAddScene(id); });
    }
};
}
