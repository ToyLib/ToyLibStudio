#pragma once

#include <filesystem>
#include <deque>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <string_view>

struct lua_State;

namespace toy::kit {
namespace runtime { class LuaStateBehavior; }

// プレビュー専用。ゲーム実行時は print を通常のログにだけ送る。
class LuaLog
{
public:
    void Append(std::string_view text);
    void Clear() { mLines.clear(); }
    const auto& Lines() const { return mLines; }

private:
    std::deque<std::string> mLines;
};

// 読み込んだファイルだけを監視する。見つからなかったモジュールも作成後に再試行する。
struct LuaPreview
{
    LuaLog log;
    using Sources = std::map<std::filesystem::path, std::optional<std::string>>;
    Sources sources; // 現在の環境が読み込んだファイル。遅延 require も含む。
    Sources failed;  // 復旧した旧環境とは別に、失敗した読み込みを監視する。
    unsigned attempt = 0;
    unsigned revision = 0;
    bool Changed() const;
};

// 1 インスタンスにつき独立した Lua 環境。読み込みに失敗した場合は前の環境を維持する。
class LuaEngine
{
public:
    // プロセス全体の生存環境数と変更監視の累積呼び出し数。
    static int LiveStates();
    static unsigned long long PreviewChecks();

    // コンパイルのみ。成功時は空文字列を返す。
    static std::string CheckSyntax(std::string_view source);
    bool LoadFile(const std::filesystem::path& path);
    bool LoadSource(std::string_view source, const std::string& name = "script");

    // 戻り値は破棄する。失敗時の詳細は次の操作まで取得できる。
    bool Call(const std::string& function);
    bool Call(const std::string& function, double argument);
    const std::string& LastError() const { return mError; }

private:
    friend class LuaBehavior;
    friend class runtime::LuaStateBehavior;
    bool mModule = false;
    LuaLog* mConsole = nullptr;
    struct Close { void operator()(lua_State* state) const; };
    std::unique_ptr<lua_State, Close> mState;
    std::string mError;
    LuaPreview* mPreview = nullptr; // LuaBehavior が Lua 環境より長く所有する。

    bool Load(std::string_view source, const std::string& name, const std::filesystem::path* root);
    bool CallImpl(const std::string& function, const double* argument);
    bool Run(lua_State* state, int arguments, int results = 0);
    bool CaptureError(lua_State* state);
};

} // namespace toy::kit
