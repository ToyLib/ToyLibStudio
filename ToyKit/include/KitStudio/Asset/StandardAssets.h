#pragma once
#include <stdexcept>
#include "KitCore/Project/DefinitionPaths.h"

namespace toy::kit::standard {
namespace fs = std::filesystem;
// 複製単位を固定し、モデルが相対パスで参照するファイルもまとめて扱う。
struct CopyError : std::runtime_error
{
    const char* message;
    fs::path file;
    CopyError(const char* message, fs::path file = {})
        : std::runtime_error(message + file.string()), message(message), file(std::move(file)) {}
};

struct AssetGroup
{
    const char* label;
    const char* folder;
    std::vector<fs::path> files;
};

inline const AssetGroup StandardGroups[] = {
    {"Player template", toy::kit::DefinitionPaths::Characters, {"Player.json"}},
    {"NPC template", toy::kit::DefinitionPaths::Characters, {"NPC.json"}},
    {"Enemy template", toy::kit::DefinitionPaths::Characters, {"Enemy.json"}},
    {"Companion template", toy::kit::DefinitionPaths::Characters, {"Companion.json"}},
    {"Player models (7 colors each)", toy::kit::DefinitionPaths::Models,
     {"Hero/hero_f.gltf", "Hero/AceRTP_heroFUVW.png",
      "Hero/hero_f_original.gltf", "Hero/AceRTP_heroFUV0.png",
      "Hero/hero_f_blue.gltf", "Hero/AceRTP_heroFUVB.png",
      "Hero/hero_f_green.gltf", "Hero/AceRTP_heroFUVG.png",
      "Hero/hero_f_dark.gltf", "Hero/AceRTP_heroFUVN.png",
      "Hero/hero_f_red.gltf", "Hero/AceRTP_heroFUVR.png",
      "Hero/hero_f_yellow.gltf", "Hero/AceRTP_heroFUVY.png",
      "Hero/hero_m.gltf", "Hero/AceRTP_heroMUV0.png",
      "Hero/hero_m_blue.gltf", "Hero/AceRTP_heroMUVB.png",
      "Hero/hero_m_green.gltf", "Hero/AceRTP_heroMUVG.png",
      "Hero/hero_m_dark.gltf", "Hero/AceRTP_heroMUVN.png",
      "Hero/hero_m_red.gltf", "Hero/AceRTP_heroMUVR.png",
      "Hero/hero_m_white.gltf", "Hero/AceRTP_heroMUVW.png",
      "Hero/hero_m_yellow.gltf", "Hero/AceRTP_heroMUVY.png",
      "Hero/hero_f.bin", "Hero/hero_m.bin", "Hero/AceRTP_shieldUV.png", "Hero/AceRTP_swordUV.png"}},
    {"Tree image", toy::kit::DefinitionPaths::Textures, {"Field/tree.png"}},
    {"Wizard NPC model", toy::kit::DefinitionPaths::Models, {"RPGCharacters/Wizard.gltf"}},
    {"Cat model", toy::kit::DefinitionPaths::Models, {"Animals/cat.glb"}},
    {"Noriko models", toy::kit::DefinitionPaths::Models, {"Animals/noriko.glb", "Animals/NorikoNew.glb"}},
    {"Wolf model", toy::kit::DefinitionPaths::Models, {"Animals/wolf.glb"}},
    {"Field terrain", toy::kit::DefinitionPaths::Terrain, {"Field.glb"}},
    {"Rounded M+ 1c Bold font", toy::kit::DefinitionPaths::Font, {"rounded-mplus-1c-bold.ttf"}},
    {"Hermit Bold font", toy::kit::DefinitionPaths::Font, {"Hermit-Bold.otf"}},
    {"Sound effects", toy::kit::DefinitionPaths::SE, {"Cast.wav", "FireCast.wav", "Hit.wav", "Walk.wav", "MenuDecide.wav", "MenuCancel.wav"}},
};

void CopyStandardGroup(const DefinitionPaths& paths, size_t index);
}
