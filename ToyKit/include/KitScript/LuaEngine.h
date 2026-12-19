#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

struct lua_State;

namespace toy::kit {

// 1 インスタンスにつき独立した Lua 環境。読み込みに失敗した場合は前の環境を維持する。
class LuaEngine
{
public:
    bool LoadFile(const std::filesystem::path& path);
    bool LoadSource(std::string_view source, const std::string& name = "script");

    // 戻り値は破棄する。失敗時の詳細は次の操作まで取得できる。
    bool Call(const std::string& function);
    bool Call(const std::string& function, double argument);
    const std::string& LastError() const { return mError; }

private:
    friend class LuaBehavior;
    struct Close { void operator()(lua_State* state) const; };
    std::unique_ptr<lua_State, Close> mState;
    std::string mError;

    bool Load(std::string_view source, const std::string& name, const std::filesystem::path* root);
    bool CallImpl(const std::string& function, const double* argument);
    bool Run(lua_State* state, int arguments, int results = 0);
    bool CaptureError(lua_State* state);
};

} // namespace toy::kit
