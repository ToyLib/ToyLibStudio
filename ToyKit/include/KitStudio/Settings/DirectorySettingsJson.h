#pragma once

#include "KitStudio/Settings/DirectorySettings.h"
#include <memory>

namespace toy::kit {

// ファイルがない場合は既定値を返す。
DirectorySettings LoadDirectorySettings(const std::filesystem::path& file);
void CreateDirectorySettings(const std::filesystem::path& file);

// 読み取れるが形式が壊れた設定だけを、原本のバックアップ付きで初期化する。
void ResetInvalidDirectorySettings(const std::filesystem::path& file);

// 編集時だけ元の文書を保持し、未知の項目を保存して外部変更を検出する。
class DirectorySettingsDocument
{
public:
    explicit DirectorySettingsDocument(const std::filesystem::path& file);
    DirectorySettings settings;
    bool Dirty() const;
    const std::filesystem::path& File() const { return file; }
    void Save();

private:
    struct Snapshot;
    std::filesystem::path file;
    std::shared_ptr<const Snapshot> original;
};

} // namespace toy::kit
