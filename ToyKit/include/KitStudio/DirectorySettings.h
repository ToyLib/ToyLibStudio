#pragma once

#include "KitCore/DefinitionPaths.h"
#include "Utils/JsonHelper.h"

namespace toy::kit {

// 呼び出し元が指定したディレクトリ設定ファイル。未知の項目は編集時にも保持する。
class DirectorySettings
{
public:
    static void Create(const std::filesystem::path& settingsFile);
    explicit DirectorySettings(const std::filesystem::path& settingsFile);
    std::string Value(const char* folder) const;
    void Set(const char* folder, const std::string& value);
    // 既知のフォルダーだけを既定名に戻す。変更は Save までメモリ上に保持する。
    void Reset();
    bool Dirty() const { return data != original; }
    const std::filesystem::path& File() const { return file; }
    // 既定名と異なる割り当てだけを返す。絶対パス、親への移動、経路上のシンボリックリンクなどは例外にする。
    AssetManager::Directories Directories() const;
    // 読み込み後にファイルの有無や JSON の内容が変わっていれば、上書きせず例外を送出する。
    void Save();

private:
    std::filesystem::path file;
    nlohmann::json original, data;
    bool existed;
};
}
