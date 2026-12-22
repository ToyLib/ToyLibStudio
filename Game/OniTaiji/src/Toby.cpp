#include "Toby.h"
#include "CharacterStatus.h"
#include "TobyBehavior.h"
#include "KitCharacter/StateMachinePresets.h"
#include "FireBall.h"
#include "HealEffect.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCore/Audio.h"
#include "KitGameplay/Cooldown.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

namespace onitaiji {
namespace {

// TobyState はプレイヤー 1 体につき一つ。技ごとに作り直す Action より長く生きる。
// Field から Battle に移っても MP、魔法の待ち時間、発射済みの火球を引き継ぐ。
struct TobyState
{
    toy::Application* app;
    toy::kit::Character& body;
    toy::kit::PlayerMotions motions;
    toy::kit::runtime::AbilityResource magic{toy::kit::ResourcePool(100), {}};
    std::vector<std::unique_ptr<FireBall>> shots;
    std::unique_ptr<HealEffect> heal;
    toy::kit::Cooldown swordFlash;

    void FlashSword()
    {
        if (body.SetLightEnabled("SwordHit", true))
            swordFlash.Start(.12f);
    }

    // プレイヤー個体にだけ共有状態を作る。登録時や一覧出力時には呼ばれない。
    static std::shared_ptr<TobyState> Create(toy::Application* app, toy::kit::Character& body,
                                             const toy::kit::CharacterDesc& data)
    {
        if (data.role != toy::kit::CharacterRole::Player)
        {
            return {};
        }
        return std::make_shared<TobyState>(app, body, data.ResolvePlayerMotions());
    }

    // 通常時の再生速度を設定し、この個体が倒れたときの後処理を接続する。
    TobyState(toy::Application* app, toy::kit::Character& body, const toy::kit::PlayerMotions& motions)
        : app(app), body(body), motions(motions)
    {
        body.SetAnimationSpeed(1.5f);
        body.OnDamaged().Connect([&body, death = motions.death](const auto&) {
            // 致死ダメージの瞬間に攻撃判定とロックを解除し、死亡モーションを通常速度で流す。
            // シーンの遷移先は FieldSceneBase が送る Dead シグナルで決まる。
            if (!body.IsDefeated())
            {
                return;
            }
            body.SetAnimationSpeed(1.f);
            body.SetAttackColliderActive(false);
            body.ReleaseTarget();
            body.PlayAnimationOnce(death, -1);
        });
    }

    // 共通の待ち時間と演出を進め、生存中は MP を毎秒 4 回復する。
    void Update(float dt)
    {
        magic.cooldown.Update(dt);
        if (!body.IsDefeated())
        {
            magic.pool.Restore(4.f * dt);
            if (!body.IsHitStopping())
            {
                body.SetAnimationSpeed(1.5f);
            }
        }
        // 発動済みの演出は、プレイヤーが倒れた後もそれぞれの寿命まで更新する。
        UpdateEffects(dt);
    }

    // 回復の光と発射済みの火球を更新し、寿命を迎えたものを回収する。
    void UpdateEffects(float dt)
    {
        // 斬撃が中断されても消灯し、連続命中時は最後の命中から数える。
        if (swordFlash.IsActive())
        {
            swordFlash.Update(dt);
            if (swordFlash.IsReady()) body.SetLightEnabled("SwordHit", false);
        }
        if (heal)
        {
            heal->Update(body.GetPosition());
            if (heal->IsFinished())
            {
                heal.reset();
            }
        }

        // FireBall::Update が true を返すのはキャラクターへの命中を検出した一度だけ。
        for (auto& shot : shots)
        {
            if (!shot->Update(dt, body.GetLockedTarget()))
            {
                continue;
            }
            toy::kit::PlaySE(app, toy::Mount::ToyKit, "SE/Hit.wav", {.volume = 1.f});
        }
        std::erase_if(shots, [](const auto& shot) { return shot->IsFinished(); });
    }
};

// 剣の一振りを管理し、命中に合わせて効果音とヒットストップを発生させる。
class SlashAction final : public toy::kit::PlayerAttack<TobyState>
{
    // 購読をこの一振りに限定し、次の攻撃で命中音やヒットストップが重複するのを防ぐ。
    std::shared_ptr<void> hit;
public:
    std::string Id() const override { return "OniTaiji.Toby.Slash"; }
    std::string Description() const override { return "剣攻撃"; }

    // プレイヤーに設定されたモーションを使い、斬撃の判定時間と軌跡を指定する。
    toy::kit::runtime::AttackSpec Motion() const override
    {
        const auto& motions = State().motions;
        return {motions.attack, motions.idle, {.30f, .55f, 3.f, 2.5f}, true, toy::AnimFlags::Trail};
    }

    // 剣を振る音を鳴らし、この攻撃が命中したときの処理を登録する。
    void OnStarted(toy::kit::Character& body) override
    {
        toy::kit::PlaySE(State().app, toy::Mount::KitGear, "SE/Shake.wav", {.volume = .5f});
        hit = body.OnAttackHit().Subscribe([&body, &state = State()](const auto&) {
            body.StartHitStop(.08f);
            state.FlashSword();
            toy::kit::PlaySE(state.app, toy::Mount::KitGear, "SE/Attack.wav", {.volume = 1.f});
        });
    }
};

// 回復と火球は詠唱モーションの発動通知で効果を出す。最後の false で近接判定を無効にする。
// MagicAction は詠唱の開始に成功したときだけ MP を消費し、共通のクールダウンを開始する。
constexpr toy::kit::AttackTiming castTiming{.35f, .55f, 0.f, 0.f, 1.f, false};

// 二つの魔法が同じ MP と再使用の待ち時間を使う。
class TobyMagic : public toy::kit::MagicAction<TobyState>
{
    toy::kit::runtime::AbilityResource& Resource() const final { return State().magic; }
};

// 詠唱が発動点まで進んだときに Toby 自身を回復する。
class HealAction final : public TobyMagic
{
public:
    std::string Id() const override { return "OniTaiji.Toby.Heal"; }
    std::string Description() const override { return "回復"; }
    float Cost() const override { return 25.f; }
    float CooldownSeconds() const override { return 4.f; }
    toy::kit::runtime::AttackSpec Motion() const override
    {
        return {14, State().motions.idle, castTiming};
    }

    // 詠唱開始を音で知らせる。HP の変更は発動通知まで待つ。
    void OnStarted(toy::kit::Character&) override
    {
        toy::kit::PlaySE(State().app, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .5f});
    }
    // HP を 30 回復し、現在位置から回復の演出を始める。
    void OnActivate(toy::kit::Character& body) override
    {
        onitaiji::Heal(body, 30);
        State().heal = std::make_unique<HealEffect>(State().app, body.GetPosition());
    }
};

// 詠唱開始時の相手を記録し、発動時のロック状態に応じて火球を放つ。
class FireAction final : public TobyMagic
{
    uint64_t targetId = 0;
public:
    std::string Id() const override { return "OniTaiji.Toby.Fire"; }
    std::string Description() const override { return "火球"; }
    float Cost() const override { return 10.f; }
    float CooldownSeconds() const override { return 2.f; }
    toy::kit::runtime::AttackSpec Motion() const override
    {
        return {15, State().motions.idle, castTiming, true, toy::AnimFlags::Trail};
    }

    // ロック対象の ID を記録し、相手の方向に体を向けて詠唱音を鳴らす。
    void OnStarted(toy::kit::Character& body) override
    {
        const auto* target = body.GetLockedTarget();
        targetId = toy::kit::Prefab::TargetId(target);
        toy::kit::FaceTowardPointXZ(body, target->GetCenterPosition());
        toy::kit::PlaySE(State().app, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = .5f});
    }
    // 発射位置と方向を決め、生成した火球を詠唱終了後も残る TobyState に渡す。
    void OnActivate(toy::kit::Character& body) override
    {
        const Vector3 origin = body.GetPosition() + body.GetForward() * .4f + Vector3(0, 1.6f, 0);
        // 詠唱中にロックが外れたり別の敵に変わったりした場合は、正面へ直進させる。
        // 詠唱開始時のポインタを保持せず、発動時の対象と個体 ID で照合する。
        const auto* target = body.GetLockedTarget();
        const bool sameTarget = targetId != 0 && toy::kit::Prefab::TargetId(target) == targetId;
        if (!sameTarget)
        {
            target = nullptr;
        }

        Vector3 direction = target ? target->GetCenterPosition() - origin : body.GetForward();
        if (direction.LengthSq() < Math::NearZeroEpsilon)
        {
            direction = body.GetForward();
        }
        direction.Normalize();
        const toy::IntParameters hit{{"damage", 6}};
        State().shots.push_back(std::make_unique<FireBall>(State().app, origin, direction, target, body, 25.f, hit));
    }
};

// 技の途中も左右の入力で対象を切り替えられる。
class SelectTargetAction final : public toy::kit::InstantAction
{
    std::string Id() const override { return "OniTaiji.Toby.SelectTarget"; }
    std::string Description() const override { return "L1 / R1 で対象切替"; }
    bool PlayerOnly() const override { return true; }
    bool RequiresInput() const override { return true; }
    bool AllowWhileBusy() const override { return true; }

    bool Execute(toy::kit::Character& body, const toy::kit::runtime::ActionRequest& request) override
    {
        toy::kit::character::SelectPlayerTarget(body, *request.input);
        return true;
    }
};

// ロック解除は入力データを必要とせず、ヒットストップ中も受け付ける。
class ReleaseAction final : public toy::kit::InstantAction
{
    std::string Id() const override { return "OniTaiji.Toby.Release"; }
    std::string Description() const override { return "ロック解除"; }
    bool PlayerOnly() const override { return true; }
    bool AllowWhileBusy() const override { return true; }
    bool AllowDuringHitStop() const override { return true; }

    bool Execute(toy::kit::Character& body, const toy::kit::runtime::ActionRequest&) override
    {
        body.ReleaseTarget();
        return true;
    }
};

} // namespace

// 対象操作と、個体ごとの TobyState を共有する三つの技を登録する。
void Toby::RegisterActions()
{
    Action<SelectTargetAction>();
    Action<ReleaseAction>();
    Action<SlashAction>();
    Action<FireAction>();
    Action<HealAction>();
}

// 所有権は個体に残し、再生成時には古い HUD 参照が失効するようにする。
std::weak_ptr<const toy::kit::runtime::AbilityResource> Toby::Magic(
    const toy::kit::runtime::CharacterRuntime& player)
{
    auto state = player.ResidentState<TobyState>();
    if (!state)
    {
        return {};
    }
    return std::shared_ptr<const toy::kit::runtime::AbilityResource>(state, &state->magic);
}

// 探索と戦闘は同じ技を使うが、それぞれ独立して Lua 版を選べる。
void Toby::RegisterBehaviors()
{
    Behavior<TobyField>();
    Behavior<TobyBattle>();
}

// 既存のグラフと同じ条件 ID で、Kit 標準の攻撃終了待ちを使う。
void Toby::RegisterConditions()
{
    Condition("OniTaiji.Toby.TargetLocked", toy::kit::PlayerStateMachine::TargetLocked);
    Condition("OniTaiji.Toby.TargetReleased", toy::kit::PlayerStateMachine::TargetReleased);
}

// 会話・復帰・死亡は Player の標準構成。探索と戦闘の入力だけを Toby 用に差し替える。
class TobyStateMachine final : public toy::kit::PlayerStateMachine
{
public:
    TobyStateMachine() : PlayerStateMachine("OniTaiji.Toby.TargetLocked", "OniTaiji.Toby.TargetReleased") {}

private:
    void Configure() override
    {
        State("Field").Behavior<TobyField>();
        State("Battle").Behavior<TobyBattle>();
    }
};

// 本編と Designer で共有する原本を登録する。
void Toby::RegisterStates()
{
    StateMachine<TobyStateMachine>("Toby").AssignTo("Toby");
}

} // namespace onitaiji
