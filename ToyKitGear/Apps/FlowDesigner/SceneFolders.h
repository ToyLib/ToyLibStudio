#pragma once
#include "KitCore/DefinitionPaths.h"

#include "Common/Project.h"
#include "KitCore/FlowDocument.h"
#include "KitCore/FlowProject.h"
#include <ranges>

namespace flow_designer {
struct SceneFolders
{
    std::vector<std::string> ids;

    void Refresh(const toy::kit::DefinitionPaths& paths)
    {
        ids = toy::kit::SceneCatalog(paths).ids;
    }

    auto Candidates(const toy::kit::FlowDocument& flow) const
    {
        return ids | std::views::filter([&flow](const auto& id) { return flow.CanAddScene(id); });
    }
};
}
