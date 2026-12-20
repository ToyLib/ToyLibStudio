#include "Toby.h"
#include "TobyBehavior.h"
#include "FireBall.h"
#include "HealEffect.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/ResidentActions.h"
#include "KitCore/Audio.h"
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
    toy::kit::character::PlayerMotions motions;
    toy::kit::runtime::AbilityResource magic{toy::kit::ResourcePool(100), {}};
    std::vector<std::unique_ptr<FireBall>> shots;
    std::unique_ptr<HealEffect> heal;

    // 通常時の再生速度を設定し、この個体が倒れたときの後処理を接続する。
    TobyState(toy::Application* app, toy::kit::Character& body, const toy::kit::character::PlayerMotions& motions)
        : app(app), body(body), motions(motions)
    {
        body.SetAnimationSpeed(1.5f);
        body.OnDamaged().Connect([&body, death = motions.death](const auto& event) {
            // 致死ダメージの瞬間に攻撃判定とロックを解除し、死亡モーションを通常速度で流す。
            // シーンの遷移先は FieldSceneBase が送る Dead シグナルで決まる。
            if (event.remainingHp != 0) return;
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
            if (!body.IsHitStopping()) body.SetAnimationSpeed(1.5f);
        }
        // 発動済みの演出は、プレイヤーが倒れた後もそれぞれの寿命まで更新する。
        UpdateEffects(dt);
    }

    // 回復の光と発射済みの火球を更新し、寿命を迎えたものを回収する。
    void UpdateEffects(float dt)
    {
        if (heal)
        {
            heal->Update(body.GetPosition());
            if (heal->IsFinished()) heal.reset();
        }

        // FireBall::Update が true を返すのはキャラクターへの命中を検出した一度だけ。
        for (auto& shot : shots)
        {
            if (!shot->Update(dt, body.GetLockedTarget())) continue;
            toy::kit::PlaySE(app, toy::Mount::ToyKit, "SE/Hit.wav", {.volume = 1.f});
        }
        std::erase_if(shots, [](const auto& shot) { return shot->IsFinished(); });
    }
};

// 剣の一振りを管理し、命中に合わせて効果音とヒットストップを発生させる。
class SlashAction final : public toy::kit::runtime::AttackAction
{
    TobyState& player;
    // 購読をこの一振りに限定し、次の攻撃で命中音やヒットストップが重複するのを防ぐ。
    std::shared_ptr<void> hit;
public:
    // 攻撃と待機のモーション、剣の判定時間、軌跡の描画を設定する。
    explicit SlashAction(TobyState& p)
        : AttackAction({p.motions.attack, p.motions.idle, {.30f, .55f, 3.f, 2.5f}, true, toy::AnimFlags::Trail}),
          player(p) {}

    // 剣を振る音を鳴らし、この攻撃が命中したときの処理を登録する。
    void OnStarted(toy::kit::Character& body) override
    {
        toy::kit::PlaySE(player.app, toy::Mount::Studio, "SE/Shake.wav", {.volume = .5f});
        hit = body.OnAttackHit().Subscribe([&body, app = player.app](const auto&) {
            body.StartHitStop(.08f);
            toy::kit::PlaySE(app, toy::Mount::Studio, "SE/Attack.wav", {.volume = 1.f});
        });
    }
};

// 回復と火球は詠唱モーションの発動通知で効果を出す。最後の false で近接判定を無効にする。
// MagicAction は詠唱の開始に成功したときだけ MP を消費し、共通のクールダウンを開始する。
constexpr toy::kit::AttackTiming castTiming{.35f, .55f, 0.f, 0.f, 1.f, false};

// 詠唱が発動点まで進んだときに Toby 自身を回復する。
class HealAction final : public toy::kit::runtime::MagicAction
{
    TobyState& player;
public:
    // 共通の魔法リソースに対して消費 MP 25、再使用まで 4 秒を設定する。
    explicit HealAction(TobyState& p)
        : MagicAction({14, p.motions.idle, castTiming}, p.magic, 25.f, 4.f), player(p) {}

    // 詠唱開始を音で知らせる。HP の変更は発動通知まで待つ。
    void OnStarted(toy::kit::Character&) override
    {
        toy::kit::PlaySE(player.app, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .5f});
    }
    // HP を 30 回復し、現在位置から回復の演出を始める。
    void OnActivate(toy::kit::Character& body) override
    {
        body.Heal(30);
        player.heal = std::make_unique<HealEffect>(player.app, body.GetPosition());
    }
};

// 詠唱開始時の相手を記録し、発動時のロック状態に応じて火球を放つ。
class FireAction final : public toy::kit::runtime::MagicAction
{
    TobyState& player;
    uint64_t targetId = 0;
public:
    // 火球の詠唱モーションと消費 MP 10、再使用まで 2 秒を設定する。
    explicit FireAction(TobyState& p)
        : MagicAction({15, p.motions.idle, castTiming, true, toy::AnimFlags::Trail}, p.magic, 10.f, 2.f),
          player(p) {}

    // ロック対象の ID を記録し、相手の方向に体を向けて詠唱音を鳴らす。
    void OnStarted(toy::kit::Character& body) override
    {
        const auto* target = body.GetLockedTarget();
        targetId = toy::kit::Prefab::TargetId(target);
        toy::kit::FaceTowardPointXZ(body, target->GetCenterPosition());
        toy::kit::PlaySE(player.app, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = .5f});
    }
    // 発射位置と方向を決め、生成した火球を詠唱終了後も残る TobyState に渡す。
    void OnActivate(toy::kit::Character& body) override
    {
        const Vector3 origin = body.GetPosition() + body.GetForward() * .4f + Vector3(0, 1.6f, 0);
        // 詠唱中にロックが外れたり別の敵に変わったりした場合は、正面へ直進させる。
        // 詠唱開始時のポインタを保持せず、発動時の対象と個体 ID で照合する。
        const auto* target = body.GetLockedTarget();
        const bool sameTarget = targetId != 0 && toy::kit::Prefab::TargetId(target) == targetId;
        if (!sameTarget) target = nullptr;

        Vector3 direction = target ? target->GetCenterPosition() - origin : body.GetForward();
        if (direction.LengthSq() < Math::NearZeroEpsilon) direction = body.GetForward();
        direction.Normalize();
        player.shots.push_back(std::make_unique<FireBall>(player.app, origin, direction, target, body, 25.f, 6));
    }
};

// ゲームをリンクした Designer と API 一覧の生成処理にも、本編と同じ登録処理を提供する。
const bool published = [] {
    toy::kit::runtime::CharacterRegistry::Publish("OniTaiji", [](auto& registry, const auto&) { RegisterToby(registry); });
    return true;
}();

// 技の実行中にも受け付ける対象切り替えとロック解除を登録する。
void RegisterTargetActions(toy::kit::runtime::CharacterRegistry& registry)
{
    // 切替は左右の入力を参照する。解除は入力データを必要とせず、ヒットストップ中も受け付ける。
    toy::kit::runtime::ActionSpec select{"OniTaiji.Toby.SelectTarget", "L1 / R1 で対象切替",
        [](toy::kit::Character& body, const toy::kit::runtime::ActionRequest& r) {
            toy::kit::character::SelectPlayerTarget(body, *r.input);
            return true;
        }, true, true};
    select.allowWhileBusy = true;
    registry.RegisterAction(std::move(select));
    toy::kit::runtime::ActionSpec release{"OniTaiji.Toby.Release", "ロック解除", [](toy::kit::Character& body, const auto&) {
        body.ReleaseTarget();
        return true;
    }, true};
    release.allowWhileBusy = release.allowDuringHitStop = true;
    registry.RegisterAction(std::move(release));
}

// 個体ごとの TobyState を共有する斬撃・回復・火球を登録し、HUD に魔法の参照を渡す。
void RegisterSkills(toy::kit::runtime::CharacterRegistry& registry,
                    std::weak_ptr<const toy::kit::runtime::AbilityResource>* hud)
{
    // 三つの技は移動と上半身を占有する。同時に実行せず、被弾したら中断する。
    toy::kit::runtime::ResidentActions<TobyState> skills(registry);
    const toy::kit::runtime::ActionPolicy policy{{"Movement", "UpperBody"}, 1, false, false, true};
    skills.Add<SlashAction>({.id = "OniTaiji.Toby.Slash", .description = "剣攻撃", .playerOnly = true, .policy = policy});
    skills.Add<FireAction>({.id = "OniTaiji.Toby.Fire", .description = "火球", .playerOnly = true, .policy = policy});
    skills.Add<HealAction>({.id = "OniTaiji.Toby.Heal", .description = "回復", .playerOnly = true, .policy = policy});
    skills.Install([hud](auto* app, toy::kit::Character& body, const auto& data) -> std::shared_ptr<TobyState> {
        if (data.role != toy::kit::character::CharacterRole::Player) return {};
        auto player = std::make_shared<TobyState>(app, body, data.player.motions);
        // 所有権は TobyState と共有し、HUD に公開するのは読み取り専用の magic だけ。
        if (hud)
            *hud = std::shared_ptr<const toy::kit::runtime::AbilityResource>(player, &player->magic);
        return player;
    });
}

} // namespace

// 操作と技を登録し、探索・戦闘の Behavior と両者を切り替える条件を定義する。
void RegisterToby(toy::kit::runtime::CharacterRegistry& registry,
                    std::weak_ptr<const toy::kit::runtime::AbilityResource>* hud)
{
    RegisterTargetActions(registry);
    RegisterSkills(registry, hud);

    // Lua 版も同じ ID でこの Action 一覧を使う。どちらを実行するかは Toby.json の各ステートで選ぶ。
    const std::vector<std::string> required{"ToyKit.Move", "ToyKit.Jump", "OniTaiji.Toby.SelectTarget",
        "OniTaiji.Toby.Release", "OniTaiji.Toby.Heal", "OniTaiji.Toby.Slash", "OniTaiji.Toby.Fire"};
    registry.RegisterBehavior<TobyField>("OniTaiji.Toby.Field", required);
    registry.RegisterBehavior<TobyBattle>("OniTaiji.Toby.Battle", required);

    // ロックの変化だけでステートを抜けると、開始した技が途中で終了する。
    // Action と攻撃モーションが両方終わってから、Agent が Field と Battle を切り替える。
    registry.conditions.emplace("OniTaiji.Toby.TargetLocked", [](const toy::kit::runtime::Observation& o) {
        return o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    });
    registry.conditions.emplace("OniTaiji.Toby.TargetReleased", [](const toy::kit::runtime::Observation& o) {
        return !o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    });
}

} // namespace onitaiji
