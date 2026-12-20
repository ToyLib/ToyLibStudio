#include "Utils/Log.h"
#include "SettingsFile.h"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace toy::launcher
{
namespace
{

namespace fs = std::filesystem;
using nlohmann::ordered_json;

constexpr const char* DEFAULT_DIR = "ToyLib/Settings";
constexpr const char* USER_DIR = "Game/Settings/System";

bool ReadJson(const fs::path& path, ordered_json& out, std::string& error)
{
    std::ifstream stream(path);
    if (!stream)
    {
        error = "ファイルを開けません: " + path.generic_string();
        return false;
    }

    try
    {
        stream >> out;
    }
    catch (const nlohmann::json::exception& e)
    {
        error = path.generic_string() + " を読み込めません: " + e.what();
        return false;
    }

    if (!out.is_object())
    {
        error = path.generic_string() + " の形式が正しくありません";
        return false;
    }

    if (path.filename() == "Application_Settings.json" && out.contains("debug"))
    {
        error = path.generic_string() + " の debug を developerMode に変更してください";
        return false;
    }
    return true;
}

// 書き込みに失敗しても元のファイルが残るように、別名に書いてから置き換える
bool WriteJson(const fs::path& path, const ordered_json& data, std::string& error)
{
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);

    fs::path temporary = path;
    temporary += ".tmp";

    try
    {
        std::ofstream stream(temporary);
        stream << data.dump(2) << '\n';
        stream.close();
        if (!stream)
        {
            error = "書き込めません: " + path.generic_string();
            return false;
        }
    }
    catch (const nlohmann::json::exception& e)
    {
        error = "保存できない値があります: " + std::string(e.what());
        return false;
    }

    fs::rename(temporary, path, ec);
    if (ec)
    {
        error = "保存できません: " + path.generic_string() + " (" + ec.message() + ")";
        return false;
    }

    return true;
}

} // namespace

void LoadSettingsFile(SettingsFile& file)
{
    LoadDefaultSettings(file);
    file.dirty = false;
    if (!file.loaded)
    {
        return;
    }

    const fs::path userPath = fs::path(USER_DIR) / file.fileName;
    std::error_code ec;
    if (!fs::exists(userPath, ec))
    {
        return;
    }

    ordered_json user;
    if (!ReadJson(userPath, user, file.error))
    {
        file.loaded = false;
        return;
    }

    // 実行時の読み込み (JsonHelper::LoadWithUserOverride) と同じ重ね方
    file.data.merge_patch(user);
}

void LoadDefaultSettings(SettingsFile& file)
{
    file.error.clear();
    file.data = ordered_json::object();
    file.loaded = ReadJson(fs::path(DEFAULT_DIR) / file.fileName, file.data, file.error);
    file.dirty = file.loaded;
}

bool SaveSettingsFile(SettingsFile& file)
{
    file.error.clear();

    const fs::path userPath = fs::path(USER_DIR) / file.fileName;
    if (!WriteJson(userPath, file.data, file.error))
    {
        return false;
    }

    toy::Log("[Launch] Saved %s", userPath.generic_string().c_str());
    file.dirty = false;
    return true;
}

} // namespace toy::launcher
