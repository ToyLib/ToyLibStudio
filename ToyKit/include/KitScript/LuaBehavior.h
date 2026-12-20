#pragma once

#include "Input/InputSystem.h"
#include "KitBehavior/IBehavior.h"
#include "KitPrefab/TargetHandle.h"
#include "KitScript/LuaEngine.h"
#include "KitScript/LuaAPIRegistry.h"
#include "KitCharacter/Control/PlayerControlDesc.h"
#include <limits>
#include <map>
#include <variant>
#include <array>
#include <vector>
#include <optional>
#include <initializer_list>
#include <utility>

namespace toy::kit {

// ゲームが渡す値はコピーする。表は名前付きのスカラーだけを持つ。
using LuaScalar = std::variant<bool, int, float, std::string>;
using LuaTable = std::map<std::string, LuaScalar>;
using LuaArgument = std::variant<bool, int, float, std::string, LuaTable>;

// Call の読み取り関数の実行中だけ有効。Field は省略時に既定値を保つ。
class LuaResult
{
public:
    LuaResult(const LuaResult&) = delete;
    bool IsFalse() const;
    bool IsTable() const;
    bool Number(float& value) const;
    bool Field(const char* key, float& value) const;
    bool Field(const char* key, int& value, int minimum = std::numeric_limits<int>::lowest()) const;
    bool Field(const char* key, bool& value) const;

private:
    friend class LuaBehavior;
    explicit LuaResult(lua_State* state) : mState(state) {}
    lua_State* mState;
};

// Lua の self は個体ごとに保持する。入力から返された技名の解釈はゲーム側に任せる。
class LuaBehavior final : public IBehavior
{
public:
    explicit LuaBehavior(std::filesystem::path path, LuaAPIRegistry game = {})
        : mGame(std::move(game)), mPath(std::move(path)) {}
    static const LuaAPIRegistry& StandardAPI();
    const LuaAPIRegistry& GameAPI() const { return mGame; }
    LuaBehavior(const LuaBehavior&) = delete;
    LuaBehavior& operator=(const LuaBehavior&) = delete;

    // テスト用。OnStart より前に有効化し、初期化時の print も表示する。
    void EnablePreview()
    {
        if (!mPreview)
        {
            mPreview = std::make_unique<LuaPreview>();
        }
    }
    LuaLog* PreviewLog() { return mPreview ? &mPreview->log : nullptr; }
    const LuaPreview* Preview() const { return mPreview.get(); }
    bool ReloadPending() const { return mReloadPending; }
    bool PreviewChanged() const { return mPreview && !mReloadPending && mPreview->Changed(); }
    bool ReloadNPC();
    const std::string& ReloadError() const { return mReloadError; }
    float MoveSpeed() const { return mSpeed; }
    std::vector<std::pair<std::string, std::string>> InspectSelf() const;

    void SetParameters(const std::map<std::string, float>& values) { mParameters = values; }
    using PlayerInputHandler = std::function<void(LuaBehavior&, Prefab&, const InputState&)>;
    void SetPlayerInput(PlayerInputHandler handler) { mPlayerHandler = std::move(handler); }
    void SetPlayerState(std::string game, std::string state)
    {
        mEnvironment = LuaAPIRegistry::Scope::Player;
        mGameName = std::move(game);
        mStateName = std::move(state);
    }
    void SetNPCMotions(int idle, int walk)
    {
        mEnvironment = LuaAPIRegistry::Scope::NPC;
        mIdleClip = idle;
        mWalkClip = walk;
    }
    void SetTarget(TargetHandle target);
    std::string PrepareEnter() override;
    void OnStart(Prefab& body) override;
    void OnEnter(AgentContext& ctx) override;
    void OnExit(AgentContext& ctx) override;
    void OnUpdate(Prefab& body, float dt) override;
    void OnInput(Prefab& body, const InputState& input) override;
    bool IsReady() const { return mReady; }
    const std::string& LastError() const { return mEngine.LastError(); }
    const std::string& Action() const { return mAction; }

    // Signal の一時ポインタを渡さず、数値だけをコピーする。未定義・失敗時は背後の既定動作を使う。
    struct Sound { std::string name; float volume; };
    struct Reaction
    {
        std::optional<float> hitStop;
        std::optional<Sound> sound;
        std::any game;
        bool proceed = true;
    };
    std::optional<Reaction> Notify(const char* callback, std::initializer_list<int> values = {});

    enum class CallStatus { Missing, Success, Failed };
    // read は戻り値が妥当なら true。false または例外ならスクリプトを停止する。
    CallStatus Call(const char* name, std::initializer_list<LuaArgument> args,
                    const std::function<bool(const LuaResult&)>& read);

    // 入力オブジェクト自体は Lua に渡さず、論理ボタンの状態だけをコピーする。
    bool ReadInput(const auto& input)
    {
        mAction.clear();
        if (!mReady)
        {
            return false;
        }
        for (size_t i = 0; i < mButtons.size(); ++i)
        {
            const auto button = static_cast<Button>(i);
            mButtons[i] = {input.Pressed(button), input.Down(button)};
        }
        return Invoke("onInput", Callback::Input);
    }

    // 入力時点の状態を渡し、成功した場合だけジャンプ・モーション・対象操作を順に適用する。
    bool ReadPlayerInput(auto& body, const auto& input, const character::PlayerMotions& motions)
    {
        mPlayer.emplace();
        auto& player = *mPlayer;
        player.movable = body.IsMovable();
        player.moving = body.IsMoving();
        player.airborne = body.GetVerticalVelocity() != 0.f;
        player.locked = body.IsTargetLocked();
        player.hitStopping = body.IsHitStopping();
        const bool success = ReadInput(input);
        const auto commands = player;
        mPlayer.reset();
        if (!success)
        {
            return false;
        }

        if (!commands.hitStopping)
        {
            if (commands.movable)
            {
                if (commands.jump)
                {
                    body.Jump();
                    body.PlayAnimationOnce(motions.jump, motions.idle);
                }
                if (commands.motion)
                {
                    body.PlayAnimation(motions.*commands.motion);
                }
            }
            if (commands.lock)
            {
                body.TryLockOnTarget();
            }
            if (commands.previous)
            {
                body.SelectPrevTarget();
            }
            if (commands.next)
            {
                body.SelectNextTarget();
            }
        }
        if (commands.release)
        {
            body.ReleaseTarget();
        }
        return true;
    }

private:
    friend class LuaAPIRegistry;
    friend class LuaContext;
    // Standalone scripts handle both input and notifications.
    std::optional<LuaAPIRegistry::Scope> mEnvironment;
    std::string mGameName, mStateName;
    PlayerInputHandler mPlayerHandler;
    LuaAPIRegistry mGame;
    std::string mCallback;
    std::optional<Reaction> mReaction;
    static Reaction& Event(lua_State* state);
    static int PlaySound(lua_State* state);
    static int HitStop(lua_State* state);

    struct PlayerInput
    {
        bool movable, moving, airborne, locked, hitStopping;
        bool jump = false, lock = false, previous = false, next = false, release = false;
        int character::PlayerMotions::* motion = nullptr;
    };
    std::optional<PlayerInput> mPlayer;
    static PlayerInput& Player(lua_State* state);
    template<bool PlayerInput::* Field> static int Query(lua_State* state);
    template<bool PlayerInput::* Field> static int Request(lua_State* state);
    static int PlayMotion(lua_State* state);

    struct Keys { bool pressed, down; };
    std::array<Keys, static_cast<size_t>(Button::Count)> mButtons{};
    std::map<std::string, float> mParameters;
    std::filesystem::path mPath;
    std::unique_ptr<LuaPreview> mPreview;
    std::string mReloadError;
    LuaEngine mEngine;
    TargetHandle mBody, mTarget;
    int mSelf = 0;
    int mClip = -1;
    int mIdleClip = -1, mWalkClip = -1;
    float mSpeed = 0;
    bool mReady = false;
    bool mPrepared = false;
    bool mLoadFailed = false;
    bool mEntered = false;
    bool mResumeClip = false;
    bool mReloadPending = false;
    bool LoadScript();
    const Prefab* Target() const;
    std::string mAction;

    enum class Callback { Start, Input, Update };
    bool Invoke(const char* name, Callback callback, float dt = 0);
    bool PushCallback(const char* name);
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
