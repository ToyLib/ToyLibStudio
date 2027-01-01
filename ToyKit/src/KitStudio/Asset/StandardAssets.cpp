#include "KitStudio/Asset/StandardAssets.h"
#include "KitCore/Project/ProjectPaths.h"
#include <stdexcept>

namespace toy::kit::standard {
void CopyStandardGroup(const toy::kit::DefinitionPaths& paths, size_t index)
{
    if (index >= std::size(StandardGroups))
    {
        throw std::out_of_range("Unknown asset group");
    }
    const auto& group = StandardGroups[index];
    const auto& game = paths.GameRoot();
    const auto& studio = paths.DataRoot();
    if (fs::is_symlink(studio) || !fs::is_directory(studio))
    {
        throw CopyError("Check the KitGear folder.");
    }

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
                throw CopyError("Links are not supported. ", root);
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
            throw CopyError("Missing built-in asset: ", source);
        }
        if (fs::exists(target))
        {
            throw CopyError("File already exists: ", target);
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
} // namespace toy::kit::standard
