#include "Utils/Log.h"
#include "Utils/JsonHelper.h"
#include <cstdio>
#include <fstream>
#include <filesystem>

namespace JsonHelper
{
    //==========================================================================
    // 基本型
    //==========================================================================

    bool GetInt(const nlohmann::json& obj, const char* key, int& out)
    {
        if (obj.contains(key) && obj[key].is_number_integer())
        {
            out = obj[key].get<int>();
            return true;
        }
        return false;
    }

    // 整数で記述された設定値も浮動小数点として読み取れるよう、JSON の数値型全体を受け付ける。
    bool GetFloat(const nlohmann::json& obj, const char* key, float& out)
    {
        if (obj.contains(key) && obj[key].is_number())
        {
            out = obj[key].get<float>();
            return true;
        }
        return false;
    }

    bool GetBool(const nlohmann::json& obj, const char* key, bool& out)
    {
        if (obj.contains(key) && obj[key].is_boolean())
        {
            out = obj[key].get<bool>();
            return true;
        }
        return false;
    }

    bool GetString(const nlohmann::json& obj, const char* key, std::string& out)
    {
        if (obj.contains(key) && obj[key].is_string())
        {
            // 明示的に get<std::string>() で型変換
            out = obj[key].get<std::string>();
            return true;
        }
        return false;
    }

    //==========================================================================
    // 文字列配列
    //==========================================================================

    bool GetStringArray(const nlohmann::json& obj,
                        const char* key,
                        std::vector<std::string>& out)
    {
        if (!obj.contains(key) || !obj[key].is_array())
        {
            return false;
        }

        const auto& arr = obj[key];
        out.clear();
        out.reserve(arr.size());

        for (const auto& v : arr)
        {
            if (v.is_string())
            {
                out.emplace_back(v.get<std::string>());
            }
        }

        // 有効な文字列が 1 つもなければ false
        return !out.empty();
    }

    //==========================================================================
    // Vector 系
    //==========================================================================

    bool GetVector3(const nlohmann::json& obj, const char* key, Vector3& out)
    {
        if (obj.contains(key) && obj[key].is_array() && obj[key].size() == 3)
        {
            const auto& jv = obj[key];
            out = Vector3(
                jv[0].get<float>(),  // x
                jv[1].get<float>(),  // y
                jv[2].get<float>()   // z
            );
            return true;
        }
        return false;
    }

    //==========================================================================
    // JSONファイル I/O
    //==========================================================================

    bool LoadFromFile(const std::string& path, nlohmann::json& out)
    {
        std::ifstream ifs(path);
        if (!ifs)
        {
            toy::LogError("[JsonHelper] Failed to open json file: %s", path.c_str());
            return false;
        }

        try
        {
            ifs >> out;
        }
        catch (const std::exception& e)
        {
            toy::LogError("[JsonHelper] JSON parse error in %s: %s", path.c_str(), e.what());
            return false;
        }

        return true;
    }

    //==========================================================================
    // デフォルト設定 + 実行環境ごとの上書き設定の読み込み
    //==========================================================================

    bool LoadWithUserOverride(const std::string& defaultPath,
                              const std::string& userPath,
                              nlohmann::json& out,
                              bool createUserFile)
    {
        if (!LoadFromFile(defaultPath, out))
        {
            return false;
        }

        if (std::filesystem::exists(userPath))
        {
            nlohmann::json userData;
            if (LoadFromFile(userPath, userData))
            {
                // 同じキーはユーザー側の値で上書き、無いキーはデフォルトのまま
                out.merge_patch(userData);
            }
        }
        else if (createUserFile)
        {
            // 初回起動時: デフォルト値をそのままユーザー設定として生成
            SaveToFile(userPath, out);
        }

        return true;
    }

    //==========================================================================
    // JSONファイル書き込み
    //==========================================================================

    bool CreateNewFile(const std::filesystem::path& path, const nlohmann::json& data)
    {
        namespace fs = std::filesystem;
        const auto contents = data.dump(2) + "\n";
        std::error_code ec;
        if (path.has_parent_path())
        {
            fs::create_directories(path.parent_path(), ec);
        }
        if (ec)
        {
            return false;
        }
#ifdef _WIN32
        auto* out = _wfopen(path.c_str(), L"wbx");
#else
        auto* out = std::fopen(path.c_str(), "wbx");
#endif
        if (!out)
        {
            return false;
        }
        const bool written = std::fwrite(contents.data(), 1, contents.size(), out) == contents.size();
        const bool closed = std::fclose(out) == 0;
        if (!written || !closed)
        {
            fs::remove(path, ec);
            return false;
        }
        return true;
    }

    bool ReplaceWithBackup(const std::filesystem::path& path, const nlohmann::json& data)
    {
        namespace fs = std::filesystem;
        const auto contents = data.dump(2) + "\n";
        auto temp = path;
        temp += ".tmp";
        // 排他作成し、他の保存処理が使っている一時ファイルには触れない。
#ifdef _WIN32
        auto* file = _wfopen(temp.c_str(), L"wbx");
#else
        auto* file = std::fopen(temp.c_str(), "wbx");
#endif
        if (!file)
        {
            return false;
        }
        const bool written = std::fwrite(contents.data(), 1, contents.size(), file) == contents.size();
        const bool closed = std::fclose(file) == 0;

        std::error_code ec;
        if (written && closed)
        {
            // 整形前の空白や改行も含め、元ファイルをそのまま保存する。
            for (size_t n = 1; ; ++n)
            {
                auto backup = path;
                backup += (n < 10 ? ".bak0" : ".bak") + std::to_string(n);
                if (fs::copy_file(path, backup, fs::copy_options::none, ec))
                {
                    fs::rename(temp, path, ec);
                    if (!ec)
                    {
                        return true;
                    }
                    break;
                }
                if (ec != std::errc::file_exists)
                {
                    break;
                }
            }
        }
        fs::remove(temp, ec);
        return false;
    }

    bool SaveToFile(const std::string& path, const nlohmann::json& data, int indent)
    {
        // 出力先ディレクトリが無ければ作成する（例: Game/Settings/System/ の初回生成）
        std::filesystem::path filePath(path);
        if (filePath.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(filePath.parent_path(), ec);
        }

        std::ofstream ofs(path);
        if (!ofs)
        {
            toy::LogError("[JsonHelper] Failed to open json file for write: %s", path.c_str());
            return false;
        }

        ofs << data.dump(indent);
        return true;
    }

} // namespace JsonHelper
