#include "KitScript/LuaBehavior.h"
#include "KitBehavior/AgentStates.h"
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

template<class T>
bool ReadField(lua_State* state, const char* key, T& value, int minimum = INT_MIN)
{
    if (!lua_istable(state, -1))
    {
        return false;
    }
    lua_pushstring(state, key);
    const int type = lua_rawget(state, -2);
    bool valid = type == LUA_TNIL;
    if constexpr (std::is_same_v<T, float>)
    {
        const auto number = static_cast<float>(lua_tonumber(state, -1));
        if (type == LUA_TNUMBER && std::isfinite(number))
        {
            value = number;
            valid = true;
        }
    }
    else if constexpr (std::is_same_v<T, int>)
    {
        const auto number = lua_tointeger(state, -1);
        if (lua_isinteger(state, -1) && number >= minimum && number <= INT_MAX)
        {
            value = static_cast<int>(number);
            valid = true;
        }
    }
    else if (type == LUA_TBOOLEAN)
    {
        value = lua_toboolean(state, -1);
        valid = true;
    }
    lua_pop(state, 1);
    return valid;
}

void Push(lua_State* state, bool value) { lua_pushboolean(state, value); }
void Push(lua_State* state, int value) { lua_pushinteger(state, value); }
void Push(lua_State* state, float value) { lua_pushnumber(state, value); }
void Push(lua_State* state, const std::string& value) { lua_pushlstring(state, value.data(), value.size()); }
void Push(lua_State* state, const LuaTable& table)
{
    lua_createtable(state, 0, static_cast<int>(table.size()));
    for (const auto& [name, value] : table)
    {
        Push(state, name);
        std::visit([state](const auto& v) { Push(state, v); }, value);
        lua_rawset(state, -3);
    }
}

Prefab* Resolve(lua_State* state, const TargetHandle& handle)
{
    auto* body = handle.Resolve();
    if (!body)
    {
        luaL_error(state, "Behavior body expired");
    }
    return body;
}
} // namespace

LuaBehavior::PlayerInput& LuaBehavior::Player(lua_State* state)
{
    auto& player = Current(state).mPlayer;
    if (!player)
    {
        luaL_error(state, "player controls require ReadPlayerInput");
    }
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
                      "クリップ番号でアニメーションを再生", "", "self:playAnimation(0)"}, Animate);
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
        api.Standard({Kind::Function, Scope::Notify, "hitStop", "self:hitStop(seconds: number)",
                      "非負の秒数だけ停止を要求", "Notify", "self:hitStop(0.08)"}, HitStop);
        api.Standard({Kind::Function, Scope::Notify, "playSound", "self:playSound(name: string, volume?: number)",
                      "音量は 0〜1、既定 1", "Notify", "self:playSound(\"Attack\")"}, PlaySound);
        api.Standard({Kind::Property, Scope::NPC, "idleClip", "self.idleClip: integer", "待機クリップ", {}, {}});
        api.Standard({Kind::Property, Scope::NPC, "walkClip", "self.walkClip: integer", "歩行クリップ", {}, {}});
        std::string buttons, motions;
        for (auto name : Buttons)
        {
            if (name)
            {
                buttons += std::string(name) + " ";
            }
        }
        for (auto binding : character::PlayerMotionBindings)
        {
            motions += std::string(binding.key) + " ";
        }
        api.Standard({Kind::Enum, Scope::Player, "Button", "Button", buttons, {}, {}});
        api.Standard({Kind::Enum, Scope::Player, "Motion", "Motion", motions, {}, {}});
        api.Standard({Kind::Event, Scope::Common, "onStart", "onStart(self)", "初期化時に一度呼ばれる", {},
                      "function onStart(self)\n    self.state = \"Idle\"\nend"});
        api.Standard({Kind::Event, Scope::Common, "onEnter", "onEnter(self)", "状態への入場時。再入場でも呼ばれる", {},
                      "function onEnter(self)\n    self.visits = (self.visits or 0) + 1\nend"});
        api.Standard({Kind::Event, Scope::Common, "onExit", "onExit(self)", "状態を離れるときに呼ばれる", {},
                      "function onExit(self)\n    self:stop()\nend"});
        api.Standard({Kind::Event, Scope::Common, "onUpdate", "onUpdate(self, dt: number)", "更新ごとに呼ばれる。dt は経過秒数", {},
                      "function onUpdate(self, dt)\n    self:moveForward(2)\nend"});
        api.Standard({Kind::Event, Scope::Player, "onInput", "onInput(self) -> string?", "操作名を返す。nil なら要求なし。未定義時は既定操作", {},
                      "function onInput(self)\n    if self:pressed(\"A\") then self:jump() end\nend"});
        return api;
    }();
    return registry;
}

std::any& LuaContext::EventData()
{
    if (!mOwner.mReaction)
    {
        throw std::logic_error("Requires an event callback");
    }
    return mOwner.mReaction->game;
}

void LuaBehavior::SetTarget(TargetHandle target)
{
    if (auto* ctx = StateContext())
    {
        ctx->SetTarget(std::move(target));
    }
    else
    {
        mTarget = std::move(target);
    }
}

const Prefab* LuaBehavior::Target() const
{
    if (auto* context = StateContext())
    {
        return context->Target();
    }
    auto* target = mTarget.Resolve();
    return target && target->IsActive() ? target : nullptr;
}

bool LuaBehavior::LoadScript()
{
    mSelf = 0;
    if (mPreview)
    {
        ++mPreview->attempt;
        mPreview->revision = 0;
        mPreview->sources.clear();
        mPreview->failed.clear();
    }
    mEngine.mPreview = mPreview.get();
    if (!mEngine.LoadFile(mPath))
    {
        return false;
    }
    if (mIdleClip < 0 && !StateContext())
    {
        return true;
    }

    auto* state = mEngine.mState.get();
    const bool start = lua_getglobal(state, "onStart") == LUA_TFUNCTION;
    const bool update = lua_getglobal(state, "onUpdate") == LUA_TFUNCTION;
    const bool enter = lua_getglobal(state, "onEnter") == LUA_TFUNCTION;
    const bool input = lua_getglobal(state, "onInput") == LUA_TFUNCTION;
    lua_pop(state, 4);
    if (mPlayerHandler)
    {
        if (input || start || update || enter)
        {
            return true;
        }
        mEngine.mError = "Player state requires onInput, onStart, onEnter or onUpdate.";
        return false;
    }
    if (start || update || (StateContext() && enter))
    {
        return true;
    }
    mEngine.mError = StateContext() ? "State script requires onStart, onEnter or onUpdate."
                                    : "NPC script requires onStart(self) or onUpdate(self, dt).";
    return false;
}

std::string LuaBehavior::PrepareEnter()
{
    // 先にファイルと依存モジュールを読み込む。旧状態の退場前に self や本体には触れない。
    if (mReady || mPrepared)
    {
        return {};
    }
    // 成立し続ける条件で、変更のない壊れたファイルを毎フレーム実行しない。
    if (mPreview && mLoadFailed && !mPreview->Changed())
    {
        return LastError();
    }
    mPrepared = LoadScript();
    mLoadFailed = !mPrepared;
    return mPrepared ? std::string{} : LastError();
}

void LuaBehavior::OnStart(Prefab& body)
{
    mAction.clear();
    mReloadError.clear();
    mReady = false;
    mResumeClip = false;
    mLoadFailed = false;
    mSpeed = 0;
    mBody = body.GetTargetHandle();
    mClip = mIdleClip;
    if (mClip >= 0)
    {
        body.PlayAnimation(mClip);
    }
    if (!std::exchange(mPrepared, false) && !LoadScript())
    {
        return Disable();
    }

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
                if (!numeric)
                {
                    continue;
                }
                lua_pushlstring(state, key.data(), key.size());
                lua_pushnumber(state, value);
                lua_rawset(state, -3);
            }
        }
        lua_pop(state, 2);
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
    if (mPreview && mReady)
    {
        mPreview->revision = mPreview->attempt;
    }
}

void LuaBehavior::OnEnter(AgentContext& ctx)
{
    mEntered = true;
    if (mPrepared)
    {
        OnStart(ctx.Body()); // 以前失敗して停止した状態への再入場
    }
    if (std::exchange(mReloadPending, false) && ReloadNPC())
    {
        return;
    }
    if (std::exchange(mResumeClip, false) && mReady && mClip >= 0)
    {
        ctx.Body().PlayAnimation(mClip);
    }
    Invoke("onEnter", Callback::Start);
}

void LuaBehavior::OnExit(AgentContext&)
{
    Invoke("onExit", Callback::Start);
    mEntered = false;
    mResumeClip = true;
    mAction.clear();
    mSpeed = 0;
    mButtons = {};
}

bool LuaBehavior::ReloadNPC()
{
    auto* body = mBody.Resolve();
    if (!mPreview || (mIdleClip < 0 && !StateContext()))
    {
        return false;
    }
    if (StateContext() && !mEntered)
    {
        mReloadPending = mReady; // 未初期化・失敗後は PrepareEnter で新しく読む
        return true;
    }
    if (!body)
    {
        return false;
    }

    // Lua のメソッドは this を参照するため、同じ個体で新しい環境を初期化する。
    auto previous = std::move(mEngine);
    auto previousSources = std::move(mPreview->sources);
    const auto previousRevision = mPreview->revision;
    const int oldSelf = mSelf;
    const bool wasReady = mReady;
    const auto oldRotation = body->GetRotation();
    const auto oldSpeed = mSpeed;
    const int oldClip = mClip;
    const auto oldButtons = mButtons;
    const auto oldAction = mAction;
    mEngine = LuaEngine{};
    OnStart(*body);
    if (mEntered && mReady)
    {
        Invoke("onEnter", Callback::Start);
    }
    if (mReady)
    {
        mPreview->log.Append("[Reload] OK");
        return true;
    }
    if (wasReady)
    {
        mReloadError = LastError();
        mPreview->failed = std::move(mPreview->sources);
        mPreview->sources = std::move(previousSources);
        mPreview->revision = previousRevision;
        mEngine = std::move(previous);
        mSelf = oldSelf;
        mReady = true;
        mSpeed = oldSpeed;
        mButtons = oldButtons;
        mAction = oldAction;
        body->SetRotation(oldRotation);
        mClip = oldClip;
        if (oldClip >= 0)
        {
            body->PlayAnimation(oldClip);
        }
    }
    return false;
}

std::vector<std::pair<std::string, std::string>> LuaBehavior::InspectSelf() const
{
    std::vector<std::pair<std::string, std::string>> fields;
    if (!mSelf)
    {
        return fields; // 実行時エラーで停止した個体も調べられる。
    }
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
            if (lua_isboolean(state, -1))
            {
                value = lua_toboolean(state, -1) ? "true" : "false";
            }
            else if (lua_isstring(state, -1))
            {
                value = lua_tostring(state, -1);
            }
            if (value)
            {
                auto preview = [](const char* text) {
                    std::size_t end = 0;
                    while (end < 256 && text[end])
                    {
                        ++end;
                    }
                    if (!text[end])
                    {
                        return std::string(text, end);
                    }
                    while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
                    {
                        --end;
                    }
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
    if (!Invoke("onUpdate", Callback::Update, dt) || mSpeed == 0)
    {
        return;
    }
    if (auto* body = mBody.Resolve())
    {
        MoveInDirectionXZ(*body, body->GetForward(), mSpeed, dt);
    }
}

void LuaBehavior::OnInput(Prefab& body, const InputState& input)
{
    if (mPlayerHandler)
    {
        mPlayerHandler(*this, body, input);
    }
    else
    {
        ReadInput(input);
    }
}

void LuaBehavior::Disable()
{
    mReady = false;
    mSpeed = 0;
    mAction.clear();
    if (mPreview)
    {
        mPreview->log.Append("[Error] " + LastError());
    }
    toy::LogError("[LuaBehavior] %s: %s", mPath.generic_string().c_str(), LastError().c_str());
}

bool LuaBehavior::PushCallback(const char* name)
{
    if (!mReady)
    {
        return false;
    }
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
    if (!PushCallback(name))
    {
        return false;
    }
    auto* state = mEngine.mState.get();
    const bool update = callback == Callback::Update;
    const bool input = callback == Callback::Input;
    if (update)
    {
        lua_pushnumber(state, dt);
    }
    if (!mEngine.Run(state, update ? 2 : 1, input ? 1 : 0))
    {
        Disable();
        return false;
    }
    if (input)
    {
        if (lua_type(state, -1) == LUA_TSTRING)
        {
            size_t length;
            const char* value = lua_tolstring(state, -1, &length);
            mAction.assign(value, length);
            const bool playerState = mEnvironment == LuaAPIRegistry::Scope::Player;
            const auto& api = playerState ? LuaAPIRegistry::Published(mGameName) : mGame.Entries();
            const auto action = [](const auto& item) { return item.kind == LuaAPIRegistry::Kind::Action; };
            if ((playerState || std::ranges::any_of(api, action)) &&
                !std::ranges::any_of(api, [&](const auto& item) { return action(item) && item.name == mAction; }))
            {
                mEngine.mError = mPath.filename().string() + " [" + (playerState ? mStateName : "onInput") +
                    "] onInput: unknown action '" + mAction + "'";
                Disable();
            }
        }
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
    if (!reaction)
    {
        luaL_error(state, "requires an event callback");
    }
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

int LuaBehavior::HitStop(lua_State* state)
{
    const float seconds = static_cast<float>(luaL_checknumber(state, 2));
    luaL_argcheck(state, std::isfinite(seconds) && seconds >= 0, 2, "invalid hit stop duration");
    Event(state).hitStop = seconds;
    return 0;
}

std::optional<LuaBehavior::Reaction> LuaBehavior::Notify(const char* callback, std::initializer_list<int> values)
{
    if (mReaction || !PushCallback(callback))
    {
        return std::nullopt;
    }
    auto* state = mEngine.mState.get();
    mReaction.emplace();
    for (int value : values)
    {
        lua_pushinteger(state, value);
    }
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

bool LuaResult::IsFalse() const { return lua_isboolean(mState, -1) && !lua_toboolean(mState, -1); }
bool LuaResult::IsTable() const { return lua_istable(mState, -1); }
bool LuaResult::Number(float& value) const
{
    if (lua_type(mState, -1) != LUA_TNUMBER)
    {
        return false;
    }
    const auto number = static_cast<float>(lua_tonumber(mState, -1));
    if (!std::isfinite(number))
    {
        return false;
    }
    value = number;
    return true;
}
bool LuaResult::Field(const char* key, float& value) const { return ReadField(mState, key, value); }
bool LuaResult::Field(const char* key, int& value, int minimum) const { return ReadField(mState, key, value, minimum); }
bool LuaResult::Field(const char* key, bool& value) const { return ReadField(mState, key, value); }

LuaBehavior::CallStatus LuaBehavior::Call(const char* name, std::initializer_list<LuaArgument> args,
                                         const std::function<bool(const LuaResult&)>& read)
{
    if (!mReady)
    {
        return CallStatus::Failed;
    }
    if (!PushCallback(name))
    {
        return CallStatus::Missing;
    }
    auto* state = mEngine.mState.get();
    const int base = lua_gettop(state) - 2;
    if (args.size() > INT_MAX - 4 || !lua_checkstack(state, static_cast<int>(args.size()) + 4))
    {
        mEngine.mError = "Too many Lua arguments";
    }
    else
    {
        for (const auto& arg : args)
        {
            std::visit([state](const auto& v) { Push(state, v); }, arg);
        }
        if (mEngine.Run(state, 1 + static_cast<int>(args.size()), 1))
        {
            try
            {
                if (read(LuaResult(state)))
                {
                    lua_settop(state, base);
                    return CallStatus::Success;
                }
                mEngine.mError = std::string("Invalid result from ") + name;
            }
            catch (const std::exception& e)
            {
                mEngine.mError = std::string(name) + ": " + e.what();
            }
            catch (...)
            {
                mEngine.mError = std::string(name) + ": result reader failed";
            }
        }
    }
    lua_settop(state, base);
    Disable();
    return CallStatus::Failed;
}

LuaBehavior& LuaBehavior::Current(lua_State* state)
{
    return *static_cast<LuaBehavior*>(lua_touserdata(state, lua_upvalueindex(1)));
}

int LuaBehavior::Pressed(lua_State* state)
{
    if (Current(state).mCallback != "onInput")
    {
        return luaL_error(state, "requires onInput");
    }
    lua_pushboolean(state, Current(state).mButtons[luaL_checkoption(state, 2, nullptr, Buttons)].pressed);
    return 1;
}

int LuaBehavior::Down(lua_State* state)
{
    if (Current(state).mCallback != "onInput")
    {
        return luaL_error(state, "requires onInput");
    }
    lua_pushboolean(state, Current(state).mButtons[luaL_checkoption(state, 2, nullptr, Buttons)].down);
    return 1;
}

int LuaBehavior::Distance(lua_State* state)
{
    auto& self = Current(state);
    auto* target = self.Target();
    if (!target)
    {
        return 0;
    }
    lua_pushnumber(state, GetDistanceXZ(*Resolve(state, self.mBody), target->GetPosition()));
    return 1;
}

int LuaBehavior::Face(lua_State* state)
{
    auto& self = Current(state);
    auto* target = self.Target();
    if (target)
    {
        FaceTowardPointXZ(*Resolve(state, self.mBody), target->GetPosition());
    }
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
