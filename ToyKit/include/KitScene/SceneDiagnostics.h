#pragma once

#include "KitScene/SceneLayoutDesc.h"
#include "KitUI/HUD/HudLayoutDesc.h"

namespace toy { class AssetManager; }

namespace toy::kit {

// 起動時とエディタの下書きで同じ検査を使う。素材のロードや Actor 生成は行わない。
struct SceneDiagnostics
{
    const AssetManager& assets;
    std::string layoutFile, hudFile;
    std::vector<std::string> issues;

    void Report(const std::string& file, const std::string& id, const std::string& reason);
    bool layoutBlocked = false;
    void BlockLayout(const std::string& id, const std::string& reason)
    {
        layoutBlocked = true;
        Report(layoutFile, id, reason);
    }
    void Asset(const std::string& file, const std::string& id, const std::string& path);
    void CheckLayout(const SceneLayoutDesc& scene);
    void CheckHud(const HudLayoutDesc& hud, const HudBindings& bindings);
    void RequireWidget(const HudLayoutDesc& hud, const std::string& id, HudSlotType type);
};

} // namespace toy::kit
