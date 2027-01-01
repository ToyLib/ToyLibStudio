#pragma once

#include "KitCore/Project/DefinitionPaths.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "KitUI/HUD/HudBindings.h"
#include <map>


namespace toy::kit {

struct CharacterDesc;

// 解決時に収集する診断用の情報。素材の存在は検査時に確認する。
struct SceneLayoutReferences
{
    struct Entry
    {
        std::string file;
        std::vector<std::string> assets;
        std::string error;
    };
    using Entries = std::map<std::string, Entry>;
    Entries terrains, characters, objects, particles;
    void AddCharacter(const std::string& file, const CharacterDesc& data);
};

// 起動時とエディタの下書きで同じ検査を使う。素材のロードや Actor 生成は行わない。
struct SceneDiagnostics
{
    DefinitionPaths paths;
    std::string layoutFile, hudFile;
    std::vector<std::string> issues;

    void Report(const std::string& file, const std::string& id, const std::string& reason);
    bool layoutBlocked{};
    void BlockLayout(const std::string& id, const std::string& reason)
    {
        layoutBlocked = true;
        Report(layoutFile, id, reason);
    }
    void Asset(const std::string& file, const std::string& id, const std::string& path);
    void CheckLayout(const SceneLayoutDesc& scene, const SceneLayoutReferences& references);
    void CheckHud(const HudLayoutDesc& hud, const HudBindings& bindings);
    void RequireWidget(const HudLayoutDesc& hud, const std::string& id, HudSlotType type);
};

} // namespace toy::kit
