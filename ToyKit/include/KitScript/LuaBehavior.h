#pragma once

#include "Input/InputSystem.h"
#include "KitBehavior/IBehavior.h"
#include "KitPrefab/TargetHandle.h"
#include "KitScript/LuaEngine.h"
#include "KitScript/LuaAPIRegistry.h"
#include "KitCharacter/Control/PlayerControlDesc.h"
#include "KitCharacter/CharacterCombat.h"
#include <array>
#include <vector>
#include <optional>
#include <initializer_list>
#include <utility>

namespace toy::kit {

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
    void EnablePreview() { if (!mPreview) mPreview = std::make_unique<LuaPreview>(); }
    LuaLog* PreviewLog() { return mPreview ? &mPreview->log : nullptr; }
    bool PreviewChanged() const { return mPreview && mPreview->Changed(); }
    bool ReloadNPC();
    const std::string& ReloadError() const { return mReloadError; }
    float MoveSpeed() const { return mSpeed; }
    std::vector<std::pair<std::string, std::string>> InspectSelf() const;

    void SetParameters(const std::map<std::string, float>& values) { mParameters = values; }
    void SetNPCMotions(int idle, int walk) { mIdleClip = idle; mWalkClip = walk; }
    void SetTarget(TargetHandle target) { mTarget = target; }
    void OnStart(Prefab& body) override;
    void OnUpdate(Prefab& body, float dt) override;
    void OnInput(Prefab& body, const InputState& input) override;
    bool IsReady() const { return mReady; }
    const std::string& LastError() const { return mEngine.LastError(); }
    const std::string& Action() const { return mAction; }

    // Signal の一時ポインタを渡さず、数値だけをコピーする。未定義・失敗時は背後の既定動作を使う。
    struct Sound { std::string name; float volume; };
    struct ProjectileRequest { std::string name; float speed; int damage; };
    struct Reaction
    {
        std::optional<float> hitStop;
        std::optional<Sound> sound;
        std::optional<ProjectileRequest> projectile;
        std::string effect;
        bool proceed = true;
    };
    std::optional<Reaction> Notify(const char* callback, std::initializer_list<int> values = {});

    struct PlayerSettings { float maxMp, animationSpeed; };
    PlayerSettings ReadPlayerSettings(PlayerSettings fallback);
    struct CombatState
    {
        int hp, maxHp;
        float mp, maxMp;
        bool magicReady;
    };
    struct AttackPlan
    {
        AttackTiming timing;
        float mpCost = 0;
        float cooldown = 0;
        int heal = 0;
        int clip = -1; // 未指定ならキャラクターの攻撃モーション
        bool trail = false;
    };

    // false は Lua が技を見送った場合のみ。未定義・エラー時には呼び出し側の既定値を使う。
    bool PlanAttack(const char* action, const CombatState& stats, AttackPlan& plan);
    float MpRegen(float dt, float mp, float maxMp, float fallback);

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
        if (!success) return false;

        if (!commands.hitStopping)
        {
            if (commands.movable)
            {
                if (commands.jump)
                {
                    body.Jump();
                    body.PlayAnimationOnce(motions.jump, motions.idle);
                }
                if (commands.motion) body.PlayAnimation(motions.*commands.motion);
            }
            if (commands.lock) body.TryLockOnTarget();
            if (commands.previous) body.SelectPrevTarget();
            if (commands.next) body.SelectNextTarget();
        }
        if (commands.release) body.ReleaseTarget();
        return true;
    }

private:
    friend class LuaAPIRegistry;
    friend class LuaContext;
    LuaAPIRegistry mGame;
    std::string mCallback;
    std::optional<Reaction> mReaction;
    static Reaction& Event(lua_State* state);
    static int PlaySound(lua_State* state);
    static int PlayEffect(lua_State* state);
    static int SpawnProjectile(lua_State* state);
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
