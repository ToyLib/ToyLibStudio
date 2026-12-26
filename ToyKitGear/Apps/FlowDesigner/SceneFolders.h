#pragma once
#include "../../../Game/ProjectData.h"

#include "Common/Project.h"
#include "KitCore/FlowDocument.h"
#include "KitCore/FlowProject.h"
#include <ranges>

namespace flow_designer {
struct SceneFolders
{
    std::vector<std::string> ids;

    void Refresh(const std::filesystem::path& game)
    {
        ids = toy::kit::ListFlowScenes(game_entry::ProjectData(game));
    }

    auto Candidates(const toy::kit::FlowDocument& flow) const
    {
        return ids | std::views::filter([&flow](const auto& id) { return flow.CanAddScene(id); });
    }
};
}
