#pragma once

#include <filesystem>
#include <deque>
#include <memory>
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

// 1 インスタンスにつき独立した Lua 環境。読み込みに失敗した場合は前の環境を維持する。
class LuaEngine
{
public:
    // プロセス全体の生存環境数。
    static int LiveStates();

    // コンパイルのみ。成功時は空文字列を返す。
    static std::string CheckSyntax(std::string_view source);
    // ToyKit/Assets/Scripts/Utilities を指定した環境だけで ToyKit.Utilities.* を解決する。次の Load から有効。
    void SetUtilityDirectory(const std::filesystem::path& root) { mUtilityDirectory = root; }
    bool LoadFile(const std::filesystem::path& path);
    bool LoadSource(std::string_view source, const std::string& name = "script");

    // 戻り値は破棄する。失敗時の詳細は次の操作まで取得できる。
    bool Call(const std::string& function);
    bool Call(const std::string& function, double argument);
    const std::string& LastError() const { return mError; }

private:
    friend class runtime::LuaStateBehavior;
    friend class FlightScript;
    std::filesystem::path mUtilityDirectory;
    bool mModule = false;
    LuaLog* mConsole = nullptr;
    struct Close { void operator()(lua_State* state) const; };
    std::unique_ptr<lua_State, Close> mState;
    std::string mError;

    bool Load(std::string_view source, const std::string& name, const std::filesystem::path* root);
    bool CallImpl(const std::string& function, const double* argument);
    bool Run(lua_State* state, int arguments, int results = 0);
    bool CaptureError(lua_State* state);
};

} // namespace toy::kit
