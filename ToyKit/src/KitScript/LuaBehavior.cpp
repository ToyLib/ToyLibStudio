#include "KitScript/LuaBehavior.h"
#include "KitGameplay/MovementUtil.h"
#include "KitPrefab/Prefab.h"
#include "Utils/Log.h"
#include <lua.hpp>
#include <algorithm>
#include <climits>
#include <type_traits>

namespace toy::kit {
namespace {
constexpr const char* Buttons[] = {
    "A", "B", "X", "Y", "L1", "L2", "R1", "R2", "Start", "Select",
    "DPadUp", "DPadDown", "DPadLeft", "DPadRight", "Up", "Left", "Down", "Right", nullptr
};
static_assert(std::size(Buttons) == static_cast<size_t>(Button::Count) + 1);

// 省略した項目は既定値を維持する。Lua のメタメソッドを呼ばずに値を検証する。
template<class T>
bool ReadField(lua_State* state, const char* key, T& value)
{
    lua_pushstring(state, key);
    const int type = lua_rawget(state, -2);
    bool valid = type == LUA_TNIL;
    if constexpr (std::is_same_v<T, float>)
    {
        if (type == LUA_TNUMBER)
        {
            value = static_cast<float>(lua_tonumber(state, -1));
            valid = std::isfinite(value) && value >= 0;
        }
    }
    else if constexpr (std::is_same_v<T, int>)
    {
        if (lua_isinteger(state, -1))
        {
            const auto number = lua_tointeger(state, -1);
            valid = number >= 0 && number <= INT_MAX;
            if (valid) value = static_cast<int>(number);
        }
    }
    else
    {
        static_assert(std::is_same_v<T, bool>);
        if (type == LUA_TBOOLEAN)
        {
            value = lua_toboolean(state, -1);
            valid = true;
        }
    }
    lua_pop(state, 1);
    return valid;
}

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

const LuaAPIRegistry& LuaBehavior::StandardAPI()
{
    using Kind = LuaAPIRegistry::Kind;
    using Scope = LuaAPIRegistry::Scope;
    static const auto registry = [] {
        LuaAPIRegistry api;
        api.Standard({Kind::Function, Scope::Common, "distanceToTarget", "self:distanceToTarget() -> number?",
                      "対象との水平距離。対象がいない場合は nil", "", "self:distanceToTarget()"}, Distance);
        api.Standard({Kind::Function, Scope::Common, "lookAtTarget", "self:lookAtTarget()",
                      "対象の方向を向く。対象がいない場合は何もしない", "", "self:lookAtTarget()"}, Face);
        api.Standard({Kind::Function, Scope::Common, "moveForward", "self:moveForward(speed: number)",
                      "前進する。負数で後退。毎フレーム指定する", "onUpdate", "self:moveForward(2)"}, Move);
        api.Standard({Kind::Function, Scope::Common, "stop", "self:stop()",
                      "このフレームの移動を取り消す", "onUpdate", "self:stop()"}, Stop);
        api.Standard({Kind::Function, Scope::Common, "playAnimation", "self:playAnimation(clip: integer)",
                      "クリップ番号でアニメーションを再生", "", "self:playAnimation(self.idleClip)"}, Animate);
        api.Standard({Kind::Function, Scope::Player, "pressed", "self:pressed(button: Button) -> boolean",
                      "押した瞬間", "onInput", "self:pressed(\"A\")"}, Pressed);
        api.Standard({Kind::Function, Scope::Player, "down", "self:down(button: Button) -> boolean",
                      "押している間", "onInput", "self:down(\"L2\")"}, Down);
        api.Standard({Kind::Function, Scope::Player, "isMovable", "self:isMovable() -> boolean",
                      "行動可能か", "onInput", "self:isMovable()"}, Query<&PlayerInput::movable>);
        api.Standard({Kind::Function, Scope::Player, "isMoving", "self:isMoving() -> boolean",
                      "移動中か", "onInput", "self:isMoving()"}, Query<&PlayerInput::moving>);
        api.Standard({Kind::Function, Scope::Player, "isAirborne", "self:isAirborne() -> boolean",
                      "上下の速度がゼロ以外か", "onInput", "self:isAirborne()"}, Query<&PlayerInput::airborne>);
        api.Standard({Kind::Function, Scope::Player, "isTargetLocked", "self:isTargetLocked() -> boolean",
                      "入力開始時にロック中か", "onInput", "self:isTargetLocked()"}, Query<&PlayerInput::locked>);
        api.Standard({Kind::Function, Scope::Player, "isHitStopping", "self:isHitStopping() -> boolean",
                      "ヒットストップ中か", "onInput", "self:isHitStopping()"}, Query<&PlayerInput::hitStopping>);
        api.Standard({Kind::Function, Scope::Player, "jump", "self:jump()",
                      "ジャンプを予約", "onInput", "self:jump()"}, Request<&PlayerInput::jump>);
        api.Standard({Kind::Function, Scope::Player, "playMotion", "self:playMotion(name: Motion)",
                      "名前でモーションを予約", "onInput", "self:playMotion(\"run\")"}, PlayMotion);
        api.Standard({Kind::Function, Scope::Player, "tryLockOnTarget", "self:tryLockOnTarget()",
                      "ロックを予約。結果は次の入力で確認", "onInput", "self:tryLockOnTarget()"}, Request<&PlayerInput::lock>);
        api.Standard({Kind::Function, Scope::Player, "selectPrevTarget", "self:selectPrevTarget()",
                      "前の対象を選ぶ", "onInput", "self:selectPrevTarget()"}, Request<&PlayerInput::previous>);
        api.Standard({Kind::Function, Scope::Player, "selectNextTarget", "self:selectNextTarget()",
                      "次の対象を選ぶ", "onInput", "self:selectNextTarget()"}, Request<&PlayerInput::next>);
        api.Standard({Kind::Function, Scope::Player, "releaseTarget", "self:releaseTarget()",
                      "ヒットストップ中もロック解除可", "onInput", "self:releaseTarget()"}, Request<&PlayerInput::release>);
        api.Standard({Kind::Function, Scope::Player, "hitStop", "self:hitStop(seconds: number)",
                      "非負の秒数だけ停止を要求", "Notify", "self:hitStop(0.08)"}, HitStop);
        api.Standard({Kind::Function, Scope::Player, "playSound", "self:playSound(name: string, volume?: number)",
                      "音量は 0〜1、既定 1", "Notify", "self:playSound(\"Attack\")"}, PlaySound);
        api.Standard({Kind::Function, Scope::Player, "playEffect", "self:playEffect(name: string)",
                      "回復演出を要求", "onHeal", "self:playEffect(\"Heal\")"}, PlayEffect);
        api.Standard({Kind::Function, Scope::Player, "spawnProjectile", "self:spawnProjectile(name: string, speed: number, damage: integer)",
                      "飛び道具を要求", "onFire", "self:spawnProjectile(\"FireBall\", 25, 6)"}, SpawnProjectile);
        api.Standard({Kind::Property, Scope::NPC, "idleClip", "self.idleClip: integer", "待機クリップ", {}, {}});
        api.Standard({Kind::Property, Scope::NPC, "walkClip", "self.walkClip: integer", "歩行クリップ", {}, {}});
        std::string buttons, motions;
        for (auto name : Buttons) if (name) buttons += std::string(name) + " ";
        for (auto binding : character::PlayerMotionBindings) motions += std::string(binding.key) + " ";
        api.Standard({Kind::Enum, Scope::Player, "Button", "Button", buttons, {}, {}});
        api.Standard({Kind::Enum, Scope::Player, "Motion", "Motion", motions, {}, {}});
        api.Standard({Kind::Event, Scope::Common, "onStart", "onStart(self)", "初期化時に一度呼ばれる", {},
                      "function onStart(self)\n    self.state = \"Idle\"\nend"});
        api.Standard({Kind::Event, Scope::Common, "onUpdate", "onUpdate(self, dt: number)", "更新ごとに呼ばれる。dt は経過秒数", {},
                      "function onUpdate(self, dt)\n    self:moveForward(2)\nend"});
        api.Standard({Kind::Event, Scope::Player, "onInput", "onInput(self) -> string?", "操作名を返す。nil なら要求なし。未定義時は既定操作", {},
                      "function onInput(self)\n    if self:pressed(\"A\") then self:jump() end\nend"});
        return api;
    }();
    return registry;
}

void LuaContext::RequestProjectile(std::string name, float speed, int damage)
{
    if (!mOwner.mReaction) throw std::logic_error("Projectile requires event callback");
    if (!std::isfinite(speed) || speed <= 0 || damage < 0)
        throw std::invalid_argument("Invalid projectile speed or damage");
    mOwner.mReaction->projectile = {std::move(name), speed, damage};
}

void LuaBehavior::OnStart(Prefab& body)
{
    mAction.clear();
    mReloadError.clear();
    mSelf = 0;
    if (mPreview) mPreview->sources.clear();
    mEngine.mPreview = mPreview.get();
    mSpeed = 0;
    mBody = body.GetTargetHandle();
    mClip = mIdleClip;
    if (mClip >= 0) body.PlayAnimation(mClip);
    if (!mEngine.LoadFile(mPath)) return Disable();

    auto* state = mEngine.mState.get();
    // 宣言済みの数値だけを個体ごとに上書きする。削除済みのキーは復活させない。
    if (!mParameters.empty())
    {
        lua_pushglobaltable(state);
        lua_pushliteral(state, "parameters");
        lua_rawget(state, -2);
        if (lua_istable(state, -1))
        {
            for (const auto& [key, value] : mParameters)
            {
                lua_pushlstring(state, key.data(), key.size());
                const bool numeric = lua_rawget(state, -2) == LUA_TNUMBER;
                lua_pop(state, 1);
                if (!numeric) continue;
                lua_pushlstring(state, key.data(), key.size());
                lua_pushnumber(state, value);
                lua_rawset(state, -3);
            }
        }
        lua_pop(state, 2);
    }
    if (mIdleClip >= 0)
    {
        const bool start = lua_getglobal(state, "onStart") == LUA_TFUNCTION;
        const bool update = lua_getglobal(state, "onUpdate") == LUA_TFUNCTION;
        lua_pop(state, 2);
        if (!start && !update)
        {
            mEngine.mError = "NPC script requires onStart(self) or onUpdate(self, dt).";
            return Disable();
        }
    }
    lua_newtable(state);
    StandardAPI().Install(state, *this);
    lua_newtable(state);
    mGame.Install(state, *this);
    lua_setfield(state, -2, "game");
    if (mIdleClip >= 0)
    {
        lua_pushinteger(state, mIdleClip);
        lua_setfield(state, -2, "idleClip");
        lua_pushinteger(state, mWalkClip);
        lua_setfield(state, -2, "walkClip");
    }
    mSelf = luaL_ref(state, LUA_REGISTRYINDEX);
    mReady = true;
    mButtons = {};
    Invoke("onStart", Callback::Start);
}

bool LuaBehavior::ReloadNPC()
{
    auto* body = mBody.Resolve();
    if (!body || !mPreview || mIdleClip < 0) return false;

    // Lua のメソッドは this を参照するため、同じ個体で新しい環境を初期化する。
    auto previous = std::move(mEngine);
    const int oldSelf = mSelf;
    const bool wasReady = mReady;
    const auto oldRotation = body->GetRotation();
    const auto oldSpeed = mSpeed;
    const int oldClip = mClip;
    mEngine = LuaEngine{};
    OnStart(*body);
    if (mReady)
    {
        mPreview->log.Append("[Reload] OK");
        return true;
    }
    if (wasReady)
    {
        mReloadError = LastError();
        mEngine = std::move(previous);
        mSelf = oldSelf;
        mReady = true;
        mSpeed = oldSpeed;
        body->SetRotation(oldRotation);
        mClip = oldClip;
        body->PlayAnimation(oldClip);
    }
    return false;
}

std::vector<std::pair<std::string, std::string>> LuaBehavior::InspectSelf() const
{
    std::vector<std::pair<std::string, std::string>> fields;
    if (!mSelf) return fields; // 実行時エラーで停止した個体も調べられる。
    auto* state = mEngine.mState.get();
    const int top = lua_gettop(state);
    lua_rawgeti(state, LUA_REGISTRYINDEX, mSelf);
    lua_pushnil(state);
    // 列挙中のキーを文字列に変換しない。テーブルや関数の評価も行わない。
    for (int i = 0; i < 128 && lua_next(state, -2); ++i)
    {
        if (lua_type(state, -2) == LUA_TSTRING)
        {
            const char* key = lua_tostring(state, -2);
            const char* value = nullptr;
            if (lua_isboolean(state, -1)) value = lua_toboolean(state, -1) ? "true" : "false";
            else if (lua_isstring(state, -1)) value = lua_tostring(state, -1);
            if (value)
            {
                auto preview = [](const char* text) {
                    std::size_t end = 0;
                    while (end < 256 && text[end]) ++end;
                    if (!text[end]) return std::string(text, end);
                    while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
                    return std::string(text, end) + "...";
                };
                fields.emplace_back(preview(key), preview(value));
            }
        }
        lua_pop(state, 1);
    }
    lua_settop(state, top);
    std::sort(fields.begin(), fields.end());
    return fields;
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
    mSpeed = 0;
    mAction.clear();
    if (mPreview) mPreview->log.Append("[Error] " + LastError());
    toy::LogError("[LuaBehavior] %s: %s", mPath.generic_string().c_str(), LastError().c_str());
}

bool LuaBehavior::PushCallback(const char* name)
{
    if (!mReady) return false;
    auto* state = mEngine.mState.get();
    if (lua_getglobal(state, name) == LUA_TNIL)
    {
        lua_pop(state, 1);
        return false;
    }
    mCallback = name;
    lua_rawgeti(state, LUA_REGISTRYINDEX, mSelf);
    return true;
}

bool LuaBehavior::Invoke(const char* name, Callback callback, float dt)
{
    if (!PushCallback(name)) return false;
    auto* state = mEngine.mState.get();
    const bool update = callback == Callback::Update;
    const bool input = callback == Callback::Input;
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

LuaBehavior::Reaction& LuaBehavior::Event(lua_State* state)
{
    auto& reaction = Current(state).mReaction;
    if (!reaction) luaL_error(state, "requires an event callback");
    return *reaction;
}

int LuaBehavior::PlaySound(lua_State* state)
{
    const char* name = luaL_checkstring(state, 2);
    const float volume = static_cast<float>(luaL_optnumber(state, 3, 1));
    luaL_argcheck(state, volume >= 0 && volume <= 1, 3, "volume must be in [0, 1]");
    auto& event = Event(state);
    event.sound = Sound{name, volume};
    return 0;
}

int LuaBehavior::PlayEffect(lua_State* state)
{
    const char* name = luaL_checkstring(state, 2);
    Event(state).effect = name;
    return 0;
}

int LuaBehavior::SpawnProjectile(lua_State* state)
{
    const char* name = luaL_checkstring(state, 2);
    const float speed = static_cast<float>(luaL_checknumber(state, 3));
    const auto damage = luaL_checkinteger(state, 4);
    luaL_argcheck(state, std::isfinite(speed) && speed > 0, 3, "invalid speed");
    luaL_argcheck(state, damage >= 0 && damage <= INT_MAX, 4, "invalid damage");
    auto& event = Event(state);
    event.projectile = ProjectileRequest{name, speed, static_cast<int>(damage)};
    return 0;
}

int LuaBehavior::HitStop(lua_State* state)
{
    const float seconds = static_cast<float>(luaL_checknumber(state, 2));
    luaL_argcheck(state, std::isfinite(seconds) && seconds >= 0, 2, "invalid hit stop duration");
    Event(state).hitStop = seconds;
    return 0;
}

std::optional<LuaBehavior::Reaction> LuaBehavior::Notify(const char* callback, std::initializer_list<int> values)
{
    if (mReaction || !PushCallback(callback)) return std::nullopt;
    auto* state = mEngine.mState.get();
    mReaction.emplace();
    for (int value : values) lua_pushinteger(state, value);
    if (!mEngine.Run(state, 1 + static_cast<int>(values.size()), 1))
    {
        mReaction.reset();
        Disable();
        return std::nullopt;
    }
    mReaction->proceed = !lua_isboolean(state, -1) || lua_toboolean(state, -1);
    lua_pop(state, 1);
    return std::exchange(mReaction, std::nullopt);
}

LuaBehavior::PlayerSettings LuaBehavior::ReadPlayerSettings(PlayerSettings fallback)
{
    if (!PushCallback("onPlayerStart")) return fallback;
    auto* state = mEngine.mState.get();
    if (!mEngine.Run(state, 1, 1))
    {
        Disable();
        return fallback;
    }
    auto next = fallback;
    const bool valid = lua_istable(state, -1) &&
        ReadField(state, "maxMp", next.maxMp) && next.maxMp > 0 &&
        ReadField(state, "animationSpeed", next.animationSpeed) && next.animationSpeed > 0;
    lua_pop(state, 1);
    if (valid) return next;
    mEngine.mError = "Invalid onPlayerStart settings";
    Disable();
    return fallback;
}

bool LuaBehavior::PlanAttack(const char* action, const CombatState& stats, AttackPlan& plan)
{
    if (!PushCallback("onAttack")) return true;
    auto* state = mEngine.mState.get();
    lua_pushstring(state, action);
    lua_createtable(state, 0, 5);
    lua_pushinteger(state, stats.hp);
    lua_setfield(state, -2, "hp");
    lua_pushinteger(state, stats.maxHp);
    lua_setfield(state, -2, "maxHp");
    lua_pushnumber(state, stats.mp);
    lua_setfield(state, -2, "mp");
    lua_pushnumber(state, stats.maxMp);
    lua_setfield(state, -2, "maxMp");
    lua_pushboolean(state, stats.magicReady);
    lua_setfield(state, -2, "magicReady");
    if (!mEngine.Run(state, 3, 1))
    {
        Disable();
        return true;
    }
    if (lua_isboolean(state, -1) && !lua_toboolean(state, -1))
    {
        lua_pop(state, 1);
        return false;
    }

    // 途中まで読めた設定を残さない。rawget で Lua のメタメソッドも実行しない。
    auto next = plan;
    auto& timing = next.timing;
    const bool valid = lua_istable(state, -1) &&
        ReadField(state, "hitStart", timing.hitStart) && ReadField(state, "hitEnd", timing.hitEnd) &&
        timing.hitStart < timing.hitEnd && timing.hitEnd <= 1 &&
        ReadField(state, "range", timing.attackRange) && ReadField(state, "approach", timing.maxApproach) &&
        ReadField(state, "mpCost", next.mpCost) && ReadField(state, "cooldown", next.cooldown) &&
        ReadField(state, "heal", next.heal) && ReadField(state, "clip", next.clip) &&
        ReadField(state, "trail", next.trail);
    lua_pop(state, 1);
    if (valid) plan = next;
    else
    {
        mEngine.mError = std::string("Invalid onAttack settings for ") + action;
        Disable();
    }
    return true;
}

float LuaBehavior::MpRegen(float dt, float mp, float maxMp, float fallback)
{
    if (!PushCallback("onMpRegen")) return fallback;
    auto* state = mEngine.mState.get();
    lua_pushnumber(state, dt);
    lua_pushnumber(state, mp);
    lua_pushnumber(state, maxMp);
    if (!mEngine.Run(state, 4, 1))
    {
        Disable();
        return fallback;
    }
    const bool numeric = lua_type(state, -1) == LUA_TNUMBER;
    const float amount = static_cast<float>(lua_tonumber(state, -1));
    lua_pop(state, 1);
    if (numeric && std::isfinite(amount) && amount >= 0) return amount;
    mEngine.mError = "onMpRegen must return a finite non-negative amount";
    Disable();
    return fallback;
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
    auto& self = Current(state);
    self.mClip = static_cast<int>(clip);
    Resolve(state, self.mBody)->PlayAnimation(self.mClip);
    return 0;
}

} // namespace toy::kit
