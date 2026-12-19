#pragma once

#include "Input/InputSystem.h"
#include "KitBehavior/IBehavior.h"
#include "KitPrefab/TargetHandle.h"
#include "KitScript/LuaEngine.h"
#include <array>
#include <utility>

namespace toy::kit {

// Lua の self は個体ごとに保持する。入力から返された技名の解釈はゲーム側に任せる。
class LuaBehavior final : public IBehavior
{
public:
    explicit LuaBehavior(std::filesystem::path path) : mPath(std::move(path)) {}
    LuaBehavior(const LuaBehavior&) = delete;
    LuaBehavior& operator=(const LuaBehavior&) = delete;

    void SetTarget(TargetHandle target) { mTarget = target; }
    void OnStart(Prefab& body) override;
    void OnUpdate(Prefab& body, float dt) override;
    void OnInput(Prefab& body, const InputState& input) override;
    bool IsReady() const { return mReady; }
    const std::string& LastError() const { return mEngine.LastError(); }
    const std::string& Action() const { return mAction; }

    // 入力オブジェクト自体は Lua に渡さず、論理ボタンの状態だけをコピーする。
    bool ReadInput(const auto& input)
    {
        mAction.clear();
        if (!mReady) return false;
        for (size_t i = 0; i < mButtons.size(); ++i)
        {
            const auto button = static_cast<Button>(i);
            mButtons[i] = {input.Pressed(button), input.Down(button)};
        }
        return Invoke("onInput", Callback::Input);
    }

private:
    struct Keys { bool pressed, down; };
    std::array<Keys, static_cast<size_t>(Button::Count)> mButtons{};
    std::filesystem::path mPath;
    LuaEngine mEngine;
    TargetHandle mBody, mTarget;
    int mSelf = 0;
    float mSpeed = 0;
    bool mReady = false;
    std::string mAction;

    enum class Callback { Start, Input, Update };
    bool Invoke(const char* name, Callback callback, float dt = 0);
    void Disable();
    static LuaBehavior& Current(lua_State* state);
    static int Pressed(lua_State* state);
    static int Down(lua_State* state);
    static int Distance(lua_State* state);
    static int Face(lua_State* state);
    static int Move(lua_State* state);
    static int Stop(lua_State* state);
    static int Animate(lua_State* state);
};

} // namespace toy::kit
