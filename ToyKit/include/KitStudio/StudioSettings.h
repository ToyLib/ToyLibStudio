#pragma once

#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"

namespace toy::kit {

// ゲーム直下の KitGear/Settings.json。未知の項目は編集時にも保持する。
class StudioSettings
{
public:
    static void Create(const std::filesystem::path& game);
    explicit StudioSettings(const std::filesystem::path& game);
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
