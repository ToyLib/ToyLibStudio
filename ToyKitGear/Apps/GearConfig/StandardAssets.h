#pragma once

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
    {"主人公のひな形  Player", GearPaths::Characters, {"Player.json"}},
    {"NPC のひな形", GearPaths::Characters, {"NPC.json"}},
    {"敵のひな形  Enemy", GearPaths::Characters, {"Enemy.json"}},
    {"仲間のひな形  Companion", GearPaths::Characters, {"Companion.json"}},
    {"主人公モデル一式（男女各7色）", GearPaths::Models,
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
    {"木の画像  Tree", GearPaths::Textures, {"Field/tree.png"}},
    {"NPC モデル（Wizard）", GearPaths::Models, {"RPGCharacters/Wizard.gltf"}},
    {"動物モデル  猫", GearPaths::Models, {"Animals/cat.glb"}},
    {"動物モデル  狼", GearPaths::Models, {"Animals/wolf.glb"}},
    {"地形  Field", GearPaths::Terrain, {"Field.glb"}},
    {"フォント  Rounded M+ 1c Bold", GearPaths::Font, {"rounded-mplus-1c-bold.ttf"}},
    {"フォント  Hermit Bold", GearPaths::Font, {"Hermit-Bold.otf"}},
    {"効果音一式", GearPaths::SE, {"Cast.wav", "FireCast.wav", "Hit.wav", "Walk.wav", "MenuDecide.wav", "MenuCancel.wav"}},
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
        throw std::runtime_error("KitGear フォルダーを確認してください。");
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
                throw std::runtime_error("リンクは使用できません。 " + Utf8(root));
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
            throw std::runtime_error("標準素材がありません。 " + Utf8(source));
        }
        if (fs::exists(target))
        {
            throw std::runtime_error("同名のファイルがあります。 " + Utf8(target));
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
