#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitUI/HUD/HudJson.h"

namespace toy::kit {

// シーンの割り当てと編集対象の HUD を一緒に管理する。
class HudDocument
{
public:
    HudDocument(DefinitionPaths assets, std::string sceneID)
        : root(std::move(assets)), scene(std::move(sceneID)) {}

    void Reload();
    void Save(const HudLayoutDesc& layout);
    void Assign(const std::string& hudID);
    std::vector<std::string> CharacterIds() const;
    std::vector<std::string> AssignedScenes() const;
    std::vector<std::string> PlayerResources() const;
    std::vector<std::string> AvailableHuds() const;

    const DefinitionPaths& Paths() const { return root; }
    const HudLayoutDesc& Baseline() const { return baseline; }
    const std::string& Id() const { return assignment.hudID; }
    const std::filesystem::path& File() const { return file; }
    bool IsNew() const { return source.empty(); }

private:
    DefinitionPaths root;
    std::string scene;
    HudAssignment assignment;
    std::filesystem::path file;
    std::string source;
    HudLayoutDesc baseline;
};

} // namespace toy::kit
