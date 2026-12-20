#pragma once

#include "json.hpp" // nlohmann::json の単一ヘッダ
#include <string>
#include <filesystem>
#include <vector>
#include "Utils/MathUtil.h"

namespace JsonHelper
{
    //==========================================================================
    // 基本型の取得ヘルパー
    //--------------------------------------------------------------------------
    // ・key が存在し、かつ期待する型であれば out に代入して true を返す。
    // ・キーが存在しない場合や型が合わない場合は out を変更せず、false を返す。
    //==========================================================================

    bool GetInt   (const nlohmann::json& obj, const char* key, int&    out);
    bool GetFloat (const nlohmann::json& obj, const char* key, float&  out);
    bool GetBool  (const nlohmann::json& obj, const char* key, bool&   out);
    bool GetString(const nlohmann::json& obj, const char* key, std::string& out);

    //--------------------------------------------------------------------------
    // 文字列配列
    //--------------------------------------------------------------------------
    // ・key に対応する値が配列で、その中に string が含まれていれば out に詰める。
    // ・配列要素のうち string 以外はスキップ。
    // ・有効な string が 1 つも無い場合は false。
    //--------------------------------------------------------------------------

    bool GetStringArray(const nlohmann::json& obj,
                        const char* key,
                        std::vector<std::string>& out);

    //--------------------------------------------------------------------------
    // key: [x, y, z]
    bool GetVector3(const nlohmann::json& obj, const char* key, Vector3& out);

    //--------------------------------------------------------------------------
    // JSONファイル読み込み
    //--------------------------------------------------------------------------

    // 指定パスから JSON ファイルを開き、パース結果を out に格納する。
    // 失敗時は false（ファイルオープン失敗 or パース例外など）。
    bool LoadFromFile(const std::string& path, nlohmann::json& out);

    //--------------------------------------------------------------------------
    // デフォルト設定 + 実行環境ごとの上書き設定の読み込み
    //--------------------------------------------------------------------------
    // ・defaultPath を読み込んでベースとする（読み込めなければ false）。
    // ・userPath が存在すれば、その内容をベースにマージ（同じキーは上書き）。
    // ・userPath が存在せず createUserFile が true なら、デフォルト値で新規生成する。
    bool LoadWithUserOverride(const std::string& defaultPath,
                              const std::string& userPath,
                              nlohmann::json& out,
                              bool createUserFile = true);

    //--------------------------------------------------------------------------
    // JSONファイル書き込み
    //--------------------------------------------------------------------------

    // エディタ用。既存ファイルを .bak01 からの空き番号へコピーしてから差し替える。
    bool ReplaceWithBackup(const std::filesystem::path& path, const nlohmann::json& data);

    // 親フォルダを作成し、既存のファイルを上書きせず新規保存する。
    bool CreateNewFile(const std::filesystem::path& path, const nlohmann::json& data);

    // data を整形済み(indentスペース)JSONとして path に書き出す。
    // 失敗時は false（ファイルオープン失敗など）。
    bool SaveToFile(const std::string& path, const nlohmann::json& data, int indent = 4);
} // namespace JsonHelper
