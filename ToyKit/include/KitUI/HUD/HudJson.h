#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitUI/HUD/HudLayoutDesc.h"

namespace toy::kit {

// 定義データ/Scenes/<scene>/HUD.json がなければシーンと同名の HUD を使う。
struct HudAssignment
{
    std::filesystem::path path;
    std::string hudID;
    std::string source;
    std::filesystem::path layoutPath;
    bool shared = false;
};

struct HudLayoutSource
{
    HudLayoutDesc layout;
    std::string source;
};

HudLayoutSource ReadAssignedHud(const HudAssignment& assignment);
HudAssignment LoadHudAssignment(const DefinitionPaths& paths, const std::string& sceneID);
void SaveHudAssignment(const DefinitionPaths& paths, const std::string& sceneID,
                       const HudAssignment& original, const std::string& hudID);
HudLayoutDesc LoadSceneHud(const DefinitionPaths& paths, const std::string& sceneID);

HudLayoutDesc ParseHudLayout(const std::string& json);
HudLayoutDesc LoadHudLayout(const std::filesystem::path& file);
std::string HudLayoutJson(const HudLayoutDesc& hud);
void SaveHudLayout(const std::filesystem::path& file, const HudLayoutDesc& hud, const std::string& original);

} // namespace toy::kit
