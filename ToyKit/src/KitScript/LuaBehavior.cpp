#include "KitScript/LuaBehavior.h"
#include "KitGameplay/MovementUtil.h"
#include "KitPrefab/Prefab.h"
#include "Utils/Log.h"
#include <lua.hpp>
#include <climits>

namespace toy::kit {
namespace {
constexpr const char* Buttons[] = {
    "A", "B", "X", "Y", "L1", "L2", "R1", "R2", "Start", "Select",
    "DPadUp", "DPadDown", "DPadLeft", "DPadRight", "Up", "Left", "Down", "Right", nullptr
};
static_assert(std::size(Buttons) == static_cast<size_t>(Button::Count) + 1);

Prefab* Resolve(lua_State* state, const TargetHandle& handle)
{
    auto* body = handle.Resolve();
    if (!body) luaL_error(state, "Behavior body expired");
    return body;
}
} // namespace

LuaBehavior::PlayerInput& LuaBehavior::Player(lua_State* state)
{
    auto& player = Current(state).mPlayer;
    if (!player) luaL_error(state, "player controls require ReadPlayerInput");
    return *player;
}

template<bool LuaBehavior::PlayerInput::* Field>
int LuaBehavior::Query(lua_State* state)
{
    lua_pushboolean(state, Player(state).*Field);
    return 1;
}

template<bool LuaBehavior::PlayerInput::* Field>
int LuaBehavior::Request(lua_State* state)
{
    Player(state).*Field = true;
    return 0;
}

int LuaBehavior::PlayMotion(lua_State* state)
{
    const std::string_view name = luaL_checkstring(state, 2);
    for (const auto& binding : character::PlayerMotionBindings)
    {
        if (name == binding.key)
        {
            Player(state).motion = binding.member;
            return 0;
        }
    }
    return luaL_argerror(state, 2, "unknown player motion");
}

void LuaBehavior::OnStart(Prefab& body)
{
    mAction.clear();
    mBody = body.GetTargetHandle();
    if (!mEngine.LoadFile(mPath)) return Disable();

    auto* state = mEngine.mState.get();
    static const luaL_Reg methods[] = {
        {"pressed", Pressed}, {"down", Down}, {"distanceToTarget", Distance},
        {"lookAtTarget", Face}, {"moveForward", Move}, {"stop", Stop}, {"playAnimation", Animate},
        {"isMovable", Query<&PlayerInput::movable>}, {"isMoving", Query<&PlayerInput::moving>},
        {"isAirborne", Query<&PlayerInput::airborne>}, {"isTargetLocked", Query<&PlayerInput::locked>},
        {"isHitStopping", Query<&PlayerInput::hitStopping>},
        {"jump", Request<&PlayerInput::jump>}, {"playMotion", PlayMotion},
        {"tryLockOnTarget", Request<&PlayerInput::lock>},
        {"selectPrevTarget", Request<&PlayerInput::previous>},
        {"selectNextTarget", Request<&PlayerInput::next>},
        {"releaseTarget", Request<&PlayerInput::release>},
        {nullptr, nullptr}
    };
    lua_newtable(state);
    lua_pushlightuserdata(state, this);
    luaL_setfuncs(state, methods, 1);
    mSelf = luaL_ref(state, LUA_REGISTRYINDEX);
    mReady = true;
    mButtons = {};
    Invoke("onStart", Callback::Start);
}

void LuaBehavior::OnUpdate(Prefab&, float dt)
{
    // このフレームの最後の移動指示だけを反映する。エラー時は移動しない。
    mSpeed = 0;
    if (!Invoke("onUpdate", Callback::Update, dt) || mSpeed == 0) return;
    if (auto* body = mBody.Resolve())
        MoveInDirectionXZ(*body, body->GetForward(), mSpeed, dt);
}

void LuaBehavior::OnInput(Prefab&, const InputState& input)
{
    ReadInput(input);
}

void LuaBehavior::Disable()
{
    mReady = false;
    mAction.clear();
    toy::LogError("[LuaBehavior] %s: %s", mPath.generic_string().c_str(), LastError().c_str());
}

bool LuaBehavior::Invoke(const char* name, Callback callback, float dt)
{
    if (!mReady) return false;
    auto* state = mEngine.mState.get();
    if (lua_getglobal(state, name) == LUA_TNIL)
    {
        lua_pop(state, 1);
        return false;
    }
    const bool update = callback == Callback::Update;
    const bool input = callback == Callback::Input;
    lua_rawgeti(state, LUA_REGISTRYINDEX, mSelf);
    if (update) lua_pushnumber(state, dt);
    if (!mEngine.Run(state, update ? 2 : 1, input ? 1 : 0))
    {
        Disable();
        return false;
    }
    if (input)
    {
        if (lua_type(state, -1) == LUA_TSTRING) mAction = lua_tostring(state, -1);
        else if (!lua_isnil(state, -1))
        {
            mEngine.mError = "onInput must return an action string or nil";
            Disable();
        }
        lua_pop(state, 1);
    }
    return mReady;
}

LuaBehavior& LuaBehavior::Current(lua_State* state)
{
    return *static_cast<LuaBehavior*>(lua_touserdata(state, lua_upvalueindex(1)));
}

int LuaBehavior::Pressed(lua_State* state)
{
    lua_pushboolean(state, Current(state).mButtons[luaL_checkoption(state, 2, nullptr, Buttons)].pressed);
    return 1;
}

int LuaBehavior::Down(lua_State* state)
{
    lua_pushboolean(state, Current(state).mButtons[luaL_checkoption(state, 2, nullptr, Buttons)].down);
    return 1;
}

int LuaBehavior::Distance(lua_State* state)
{
    auto& self = Current(state);
    auto* target = self.mTarget.Resolve();
    if (!target || !target->IsActive()) return 0;
    lua_pushnumber(state, GetDistanceXZ(*Resolve(state, self.mBody), target->GetPosition()));
    return 1;
}

int LuaBehavior::Face(lua_State* state)
{
    auto& self = Current(state);
    auto* target = self.mTarget.Resolve();
    if (target && target->IsActive())
        FaceTowardPointXZ(*Resolve(state, self.mBody), target->GetPosition());
    return 0;
}

int LuaBehavior::Move(lua_State* state)
{
    const float speed = static_cast<float>(luaL_checknumber(state, 2));
    luaL_argcheck(state, std::isfinite(speed), 2, "expected finite speed");
    Current(state).mSpeed = speed;
    return 0;
}

int LuaBehavior::Stop(lua_State* state)
{
    Current(state).mSpeed = 0;
    return 0;
}

int LuaBehavior::Animate(lua_State* state)
{
    const auto clip = luaL_checkinteger(state, 2);
    luaL_argcheck(state, clip >= 0 && clip <= INT_MAX, 2, "invalid clip index");
    Resolve(state, Current(state).mBody)->PlayAnimation(static_cast<int>(clip));
    return 0;
}

} // namespace toy::kit
