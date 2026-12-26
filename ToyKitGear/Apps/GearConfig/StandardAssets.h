#pragma once
#include "GearUI/Text.h"

#include "KitCore/ProjectPaths.h"
#include "Common/Project.h"
#include "../../../Game/ProjectData.h"
#include <stdexcept>

namespace studio::config {


// 複製単位を固定し、モデルが相対パスで参照するファイルもまとめて扱う。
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
    {"Wolf model", toy::kit::DefinitionPaths::Models, {"Animals/wolf.glb"}},
    {"Field terrain", toy::kit::DefinitionPaths::Terrain, {"Field.glb"}},
    {"Rounded M+ 1c Bold font", toy::kit::DefinitionPaths::Font, {"rounded-mplus-1c-bold.ttf"}},
    {"Hermit Bold font", toy::kit::DefinitionPaths::Font, {"Hermit-Bold.otf"}},
    {"Sound effects", toy::kit::DefinitionPaths::SE, {"Cast.wav", "FireCast.wav", "Hit.wav", "Walk.wav", "MenuDecide.wav", "MenuCancel.wav"}},
};

inline void CopyStandardGroup(const fs::path& game, size_t index)
{
    if (index >= std::size(StandardGroups))
    {
        throw std::out_of_range("Unknown asset group");
    }
    const auto& group = StandardGroups[index];
    const auto studio = game_entry::DefinitionRoot(game);
    if (fs::is_symlink(studio) || !fs::is_directory(studio))
    {
        throw std::runtime_error(toy::kit::gear::Tr("Check the KitGear folder."));
    }

    const auto settings = toy::kit::LoadDirectorySettings(game_entry::SettingsFile(game));
    const toy::kit::DefinitionPaths paths(game, {studio, settings.Directories(studio)}); // 無効な設定で既定の保存先へ書き込まない。
    const auto standard = paths.Resolve(toy::kit::DefinitionPaths::Standard);
    const auto templates = [&](const char* folder) {
        return paths.Resolve(toy::kit::DefinitionPaths::StandardTemplates(folder)).lexically_relative(standard);
    };
    const auto from = std::string_view(group.folder) == toy::kit::DefinitionPaths::Characters
        ? templates(group.folder) : fs::path(group.folder);
    const bool font = std::string_view(group.folder) == toy::kit::DefinitionPaths::Font;
    const auto to = font ? paths.Resolve(fs::path(toy::Mount::Assets) / group.folder).lexically_relative(game)
                         : paths.Directory(group.folder).lexically_relative(game);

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
        enqueue(from / file, to / file);
        if (std::string_view(group.folder) == toy::kit::DefinitionPaths::Characters)
        {
            enqueue(templates(toy::kit::DefinitionPaths::StateGraphs) / file, (paths.Directory(toy::kit::DefinitionPaths::StateGraphs) / file).lexically_relative(game));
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
