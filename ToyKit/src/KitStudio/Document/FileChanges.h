#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "WriteText.h"
#include "../../KitCore/Project/SourceFile.h"
#include <optional>
#include <vector>

namespace toy::kit::detail {
// 他の編集が入ったファイルは巻き戻さず、呼び出し元へ報告する。
struct FileChange
{
    std::filesystem::path file;
    std::optional<std::string> before;
    std::string written;
};

inline void RollbackFiles(const DefinitionPaths& paths, const std::vector<FileChange>& changes)
{
    std::string failed;
    for (auto it = changes.rbegin(); it != changes.rend(); ++it)
    {
        try
        {
            if (!DefinitionPaths::IsFilePath(paths.DataRoot(), it->file) || ReadSourceFile(it->file) != it->written)
            {
                failed += " " + it->file.string();
            }
            else if (it->before)
            {
                WriteText(it->file, *it->before, true);
            }
            else
            {
                std::filesystem::remove(it->file);
            }
        }
        catch (...)
        {
            failed += " " + it->file.string();
        }
    }
    if (!failed.empty())
    {
        throw std::runtime_error("Cannot restore:" + failed);
    }
}
} // namespace toy::kit::detail
