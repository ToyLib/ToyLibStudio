#pragma once
#include "GearUI/Text.h"

#include "KitCore/ProjectPaths.h"
#include "Common/Project.h"
#include "KitStudio/StudioSettings.h"
#include <stdexcept>

namespace studio::config {
using toy::kit::GearPaths;

// 複製単位を固定し、モデルが相対パスで参照するファイルもまとめて扱う。
struct AssetGroup
{
    const char* label;
    const char* folder;
    std::vector<fs::path> files;
};

inline const AssetGroup StandardGroups[] = {
    {"Player template", GearPaths::Characters, {"Player.json"}},
    {"NPC template", GearPaths::Characters, {"NPC.json"}},
    {"Enemy template", GearPaths::Characters, {"Enemy.json"}},
    {"Companion template", GearPaths::Characters, {"Companion.json"}},
    {"Player models (7 colors each)", GearPaths::Models,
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
    {"Tree image", GearPaths::Textures, {"Field/tree.png"}},
    {"Wizard NPC model", GearPaths::Models, {"RPGCharacters/Wizard.gltf"}},
    {"Cat model", GearPaths::Models, {"Animals/cat.glb"}},
    {"Wolf model", GearPaths::Models, {"Animals/wolf.glb"}},
    {"Field terrain", GearPaths::Terrain, {"Field.glb"}},
    {"Rounded M+ 1c Bold font", GearPaths::Font, {"rounded-mplus-1c-bold.ttf"}},
    {"Hermit Bold font", GearPaths::Font, {"Hermit-Bold.otf"}},
    {"Sound effects", GearPaths::SE, {"Cast.wav", "FireCast.wav", "Hit.wav", "Walk.wav", "MenuDecide.wav", "MenuCancel.wav"}},
};

inline void CopyStandardGroup(const fs::path& game, size_t index)
{
    if (index >= std::size(StandardGroups))
    {
        throw std::out_of_range("Unknown asset group");
    }
    const auto& group = StandardGroups[index];
    const auto studio = game / GearPaths::Root;
    if (fs::is_symlink(studio) || !fs::is_directory(studio))
    {
        throw std::runtime_error(toy::kit::gear::Tr("Check the KitGear folder."));
    }

    const auto standard = toy::kit::ProjectPaths::StandardRoot(game);
    const auto from = std::string_view(group.folder) == GearPaths::Characters ? fs::path("Templates/Characters") : fs::path(group.folder);
    const toy::kit::StudioSettings settings(game);
    settings.Directories(); // 無効な設定で既定の保存先へ書き込まない。
    const bool font = std::string_view(group.folder) == GearPaths::Font;
    const auto value = font ? std::string(group.folder) : settings.Value(group.folder);
    const fs::path to(std::u8string(value.begin(), value.end()));

    auto checked = [](fs::path root, const fs::path& relative) {
        for (const auto& part : relative)
        {
            root /= part;
            if (fs::is_symlink(root))
            {
                throw std::runtime_error(toy::kit::gear::Tr("Links are not supported. ") + Utf8(root));
            }
        }
        return root;
    };

    // 全ファイルの競合を先に確認する。コピー中に失敗した場合は作成済みの分だけ戻す。
    std::vector<std::pair<fs::path, fs::path>> copies;
    auto enqueue = [&](const fs::path& sourcePath, const fs::path& targetPath) {
        const auto source = checked(standard, sourcePath);
        const auto target = checked(game, targetPath);
        if (!fs::is_regular_file(source))
        {
            throw std::runtime_error(toy::kit::gear::Tr("Missing built-in asset: ") + Utf8(source));
        }
        if (fs::exists(target))
        {
            throw std::runtime_error(toy::kit::gear::Tr("File already exists: ") + Utf8(target));
        }
        copies.emplace_back(source, target);
    };
    for (const auto& file : group.files)
    {
        enqueue(from / file, fs::path(font ? "Assets" : GearPaths::Root) / to / file);
        if (std::string_view(group.folder) == GearPaths::Characters)
        {
            enqueue("Templates/StateGraphs" / file, fs::path(GearPaths::Root) / "StateGraphs" / file);
        }
    }
    size_t copied = 0;
    try
    {
        for (const auto& [source, target] : copies)
        {
            fs::create_directories(target.parent_path());
            fs::copy_file(source, target);
            ++copied;
        }
    }
    catch (...)
    {
        std::error_code ec;
        while (copied)
        {
            fs::remove(copies[--copied].second, ec);
        }
        throw;
    }
}
} // namespace studio::config
