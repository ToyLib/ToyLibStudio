#pragma once

#include <map>
#include <deque>
#include <memory>
#include <string>
#include <string_view>

struct lua_State;

namespace toy::kit {
namespace runtime { class LuaStateBehavior; }

// require はこの読み取り専用のソースだけを参照する。実行結果は VM ごとに保持する。
struct LuaModules
{
    struct Module
    {
        std::string chunkName;
        std::shared_ptr<const std::string> source;
    };
    static constexpr std::string_view UtilitiesPrefix = "ToyKit.Utilities.";
    static bool ValidName(std::string_view name);
    std::map<std::string, Module, std::less<>> sources;
};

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
    bool LoadSource(std::string_view source, const std::string& name = "script",
                    std::shared_ptr<const LuaModules> modules = {});

    // 戻り値は破棄する。失敗時の詳細は次の操作まで取得できる。
    bool Call(const std::string& function);
    bool Call(const std::string& function, double argument);
    const std::string& LastError() const { return mError; }

private:
    friend class runtime::LuaStateBehavior;
    friend class FlightScript;
    std::shared_ptr<const LuaModules> mModules;
    bool mModule = false;
    LuaLog* mConsole = nullptr;
    struct Close { void operator()(lua_State* state) const; };
    std::unique_ptr<lua_State, Close> mState;
    std::string mError;

    bool CallImpl(const std::string& function, const double* argument);
    bool Run(lua_State* state, int arguments, int results = 0);
    bool CaptureError(lua_State* state);
};

} // namespace toy::kit
