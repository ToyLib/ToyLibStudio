#include "TestSupport.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "../../Game/OniTaiji/Actors/PlayerActions.h"
#include "TestBody.h"
#include "KitCharacter/Character.h"

namespace tests {
namespace {
using namespace toy::kit;

// 描画環境なしで、入力の順序と移動モーションを実際の処理に通す。
void PlayerControls(LuaBehavior* script)
{
    using toy::Button;
    using onitaiji::PlayerAction;
    using namespace toy::kit::character;
    struct Buttons
    {
        std::vector<Button> pressed;
        bool held = false;
        bool Pressed(Button b) const { return std::ranges::find(pressed, b) != pressed.end(); }
        bool Down(Button b) const { return b == Button::L2 && held; }
    };
    struct Player
    {
        bool locked = true, stopped = false, defeated = false, once = false;
        bool moving = true, movable = true;
        int jumps = 0, previous = 0, next = 0;
        float velocity = 0;
        int clip = -1;
        bool IsDefeated() const { return defeated; }
        bool IsMovable() const { return movable && !stopped && !defeated; }
        bool IsHitStopping() const { return stopped; }
        bool IsPlayingAnimationOnce() const { return once; }
        bool IsMoving() const { return moving; }
        bool IsTargetLocked() const { return locked; }
        float GetVerticalVelocity() const { return velocity; }
        void Jump() { ++jumps; velocity = 1; }
        void PlayAnimation(int id) { clip = id; }
        void PlayAnimationOnce(int id, int) { clip = id; }
        void SetAnimationSpeed(float) {}
        void ReleaseTarget() { locked = false; }
        void TryLockOnTarget() { locked = true; }
        void SelectPrevTarget() { ++previous; locked = true; }
        void SelectNextTarget() { ++next; locked = true; }
    } body;
    PlayerMotions motions{.idle = 1, .run = 2, .jump = 3, .lockOnMove = 4};
    int actions = 0;
    auto action = [&] { ++actions; return true; };
    const Buttons b{{Button::B}}, attack{{Button::B}, true};
    StandardPlayerInput(body, attack, motions, [] { return false; });
    CHECK(!body.locked && body.clip == motions.run);
    body.locked = true;
    auto oni = [&](const Buttons& keys) { return onitaiji::HandlePlayerInput(body, keys, motions, script); };
    CHECK(oni(attack) == PlayerAction::Slash);
    CHECK(body.jumps == 0 && body.next == 0); // エラー前に予約した操作は破棄する。
    if (script && script->IsReady()) CHECK(script->Action() == "slash");
    CHECK(body.locked && body.clip == motions.lockOnMove);
    CHECK(oni({{Button::B, Button::X, Button::Y}, true}) == PlayerAction::Heal);
    CHECK(oni({{Button::B, Button::Y}, true}) == PlayerAction::Slash);
    CHECK(oni({{Button::Y}, true}) == PlayerAction::Fire);
    CHECK(oni({{Button::Y}}) == PlayerAction::None);
    body.moving = false;
    oni({});
    CHECK(body.clip == motions.idle);
    body.moving = true;
    body.locked = false;
    oni({{Button::L1}});
    CHECK(body.clip == motions.run && body.previous == 1 && body.locked);
    oni({{Button::R1, Button::A}});
    CHECK(body.clip == motions.jump && body.jumps == 1 && body.next == 1);
    body.velocity = -1;
    oni({});
    CHECK(body.clip == motions.jump);
    body.velocity = 0;
    body.movable = false;
    CHECK(oni({{Button::A, Button::B, Button::R1}, true}) == PlayerAction::None);
    CHECK(body.jumps == 1 && body.next == 2);
    body.movable = true;
    body.stopped = true;
    oni({{Button::A, Button::L1}});
    CHECK(body.jumps == 1 && body.previous == 1);
    CHECK(oni(attack) == PlayerAction::None);
    CHECK(body.locked && actions == 0);
    CHECK(oni(b) == PlayerAction::None);
    CHECK(!body.locked);
    body.locked = true;
    StandardPlayerInput(body, b, motions, action);
    CHECK(!body.locked && actions == 0);
    body.stopped = false;
    StandardPlayerInput(body, Buttons{{Button::R1, Button::A}}, motions, action);
    CHECK(body.locked && body.clip == motions.jump && actions == 0);
    body.velocity = 0;
    StandardPlayerInput(body, Buttons{}, motions, action);
    CHECK(actions == 1 && body.clip == motions.jump); // 独自技の開始後に移動で上書きしない
    body.defeated = true;
    CHECK(oni(attack) == PlayerAction::None);
    StandardPlayerInput(body, b, motions, action);
    CHECK(body.locked && actions == 1);
}

void CombatRules(LuaBehavior& script)
{
    using namespace onitaiji;
    ResourcePool mp(100);
    Cooldown cooldown;
    auto cast = [&](PlayerAction action) { return PrepareAttack(action, script, 80, 100, mp, cooldown); };
    CHECK(!PrepareAttack(PlayerAction::Heal, script, 0, 100, mp, cooldown));
    CHECK(mp.Value() == 100 && cooldown.IsReady());
    const auto fire = cast(PlayerAction::Fire);
    CHECK(fire && !fire->timing.useHitbox && mp.Value() == 90);
    CHECK(!cast(PlayerAction::Heal));
    const auto slash = cast(PlayerAction::Slash);
    CHECK(slash && slash->timing.useHitbox && mp.Value() == 90);
    cooldown.Update(1);
    CHECK(cooldown.Progress() == 0.5f);
    cooldown.Update(1);
    const auto heal = cast(PlayerAction::Heal);
    CHECK(heal && heal->heal == 30 && mp.Value() == 65);
    cooldown.Update(4);
    CHECK(cooldown.IsReady());
    CHECK(mp.TryConsume(60));
    CHECK(!cast(PlayerAction::Fire));
    CHECK(mp.Value() == 5 && cooldown.IsReady());
    mp.Restore(onitaiji::MpRegen(script, 0.5f, mp.Value(), mp.Max(), 0));
    CHECK(mp.Value() == 7 && script.IsReady());
}

void CustomCombatRules(LuaBehavior& script)
{
    using namespace onitaiji;
    ResourcePool mp(100);
    Cooldown cooldown;
    CHECK(!PrepareAttack(PlayerAction::Heal, script, 100, 100, mp, cooldown));
    const auto heal = PrepareAttack(PlayerAction::Heal, script, 58, 100, mp, cooldown);
    CHECK(heal && heal->heal == 42 && mp.Value() == 93);
    CHECK(heal->trail && heal->clip == 9);
    SpellRequests spells;
    spells.Begin(Spell::Heal, heal->clip, heal->heal);
    spells.Activate(9);
    CHECK(spells.TakeHeal() == 42);
    CHECK(!cooldown.IsReady());
    CHECK(!PrepareAttack(PlayerAction::Heal, script, 58, 100, mp, cooldown));
    cooldown.Update(1);
    CHECK(cooldown.IsReady() && onitaiji::MpRegen(script, 0.5f, mp.Value(), mp.Max(), 0) == 3.5f);
    const auto slash = PrepareAttack(PlayerAction::Slash, script, 58, 100, mp, cooldown);
    CHECK(slash && slash->timing.hitStart == 0.1f && slash->timing.hitEnd == 0.2f);
    CHECK(slash->timing.attackRange == 5 && slash->timing.maxApproach == 1);
    const auto fire = PrepareAttack(PlayerAction::Fire, script, 58, 100, mp, cooldown);
    CHECK(fire && mp.Value() == 83 && fire->cooldown == 2 && !script.IsReady());
    CHECK(onitaiji::MpRegen(script, 1, mp.Value(), mp.Max(), 4) == 4);
}

void SpellCancellation()
{
    using namespace onitaiji;
    SpellRequests spells;
    spells.Begin(Spell::Heal, 14, 42);
    CHECK(!spells.TakeHeal());
    CHECK(spells.Matches(14) && !spells.Matches(15));
    spells.Activate(15);
    spells.Activate(14);
    CHECK(!spells.Matches(14));
    spells.Begin(Spell::Heal, 14, 10);
    CHECK(spells.TakeHeal() == 42 && !spells.TakeHeal());
    spells.Begin(Spell::Fire, 15);
    spells.Cancel();
    spells.Activate(15);
    CHECK(!spells.TakeFire());
    spells.Begin(Spell::Heal, 14);
    spells.Activate(14);
    spells.Cancel();
    CHECK(!spells.TakeHeal());
    spells.Begin(Spell::Heal, 14);
    spells.Activate(15);
    CHECK(!spells.TakeFire() && !spells.TakeHeal());
    spells.Begin(Spell::Fire, 15);
    spells.Activate(15);
    CHECK(spells.TakeFire() && !spells.TakeFire());
}
} // namespace

void RunOniTaijiTests()
{
    PlayerControls(nullptr);

    toy::Application app;
    Body body(app);
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    {
        using API = LuaAPIRegistry;
        const auto api = onitaiji::PlayerAPI();
        api.Publish("InputTest");
        const auto& published = API::Published("InputTest");
        for (const auto& command : onitaiji::InputCommands)
            CHECK(std::ranges::any_of(published, [&](const auto& info) {
                return info.kind == API::Kind::Action && info.name == command.name &&
                       info.AvailableIn(API::Scope::Player) && !info.AvailableIn(API::Scope::NPC);
            }));
        CHECK(std::ranges::any_of(published, [](const auto& info) {
            return info.name == "fireBall" && info.event == "onFire" &&
                   info.AvailableIn(API::Scope::Notify) && !info.AvailableIn(API::Scope::Player);
        }));
        LuaBehavior battle(root / "Game/OniTaiji/Assets/Scripts/PlayerBattle.lua");
        battle.SetPlayerState("InputTest", "Battle");
        battle.OnStart(body);
        PlayerControls(&battle);
        CHECK(battle.IsReady());

        LuaBehavior other(root / "Game/OniTaiji/Assets/Scripts/PlayerBattle.lua");
        other.SetPlayerState("NoActions", "Battle");
        other.OnStart(body);
        PlayerControls(&other);
        CHECK(!other.IsReady() && other.LastError().find("slash") != std::string::npos);

        LuaBehavior invalid(root / "tests/fixtures/UnknownAction.lua");
        invalid.SetPlayerState("InputTest", "Battle");
        invalid.OnStart(body);
        CHECK(invalid.IsReady());
        CHECK(!invalid.ReadInput(toy::InputState{}));
        CHECK(!invalid.IsReady() && invalid.Action().empty());
        for (auto word : {"UnknownAction.lua", "Battle", "fier"})
            CHECK(invalid.LastError().find(word) != std::string::npos);
    }
    LuaBehavior script(root / "Game/OniTaiji/Assets/Scripts/Player.lua", onitaiji::PlayerAPI());
    script.OnStart(body);
    CHECK(script.IsReady());
    const auto settings = onitaiji::ReadPlayerSettings(script, {1, 1});
    CHECK(settings.maxMp == 100 && settings.animationSpeed == 1.5f);
    PlayerControls(&script);
    CombatRules(script);
    const auto hit = script.Notify("onAttackHit", {10, 25});
    CHECK(hit && hit->hitStop == 0.08f);
    CHECK(hit->sound && hit->sound->name == "Attack");
    const auto cast = script.Notify("onFireCast");
    CHECK(cast && cast->sound && cast->sound->name == "FireCast" && cast->sound->volume == 0.5f);
    const auto fire = script.Notify("onFire");
    CHECK(fire && onitaiji::Effects(*fire).projectile && onitaiji::Effects(*fire).projectile->name == "FireBall");
    CHECK(onitaiji::Effects(*fire).projectile->damage == 6 && onitaiji::Effects(*fire).projectile->speed == 25 && !fire->sound);
    const auto heal = script.Notify("onHeal", {30});
    CHECK(heal && onitaiji::Effects(*heal).effect == "Heal" && !onitaiji::Effects(*heal).projectile);
    CHECK(script.Notify("onAttackReceived", {5}));
    const auto active = script.Notify("onAttackActive", {15});
    CHECK(active && active->proceed && !active->hitStop);
    CHECK(script.Notify("onDefeated"));
    CHECK(!script.Notify("onUnknownEvent"));
    const auto fixture = root / "tests/fixtures/LuaCombat.lua";
    LuaBehavior isolated(fixture);
    isolated.OnStart(body);
    CHECK(isolated.Call("onUnknown", {}, [](const LuaResult&) { return true; }) ==
          LuaBehavior::CallStatus::Missing);
    CHECK(isolated.IsReady());
    CHECK(!isolated.Notify("onFire") && !isolated.IsReady());
    CHECK(isolated.LastError().find("spawnProjectile") != std::string::npos);

    LuaBehavior legacy(fixture, onitaiji::PlayerAPI());
    legacy.OnStart(body);
    const auto oldFire = legacy.Notify("onFire");
    CHECK(oldFire);
    const auto& shot = onitaiji::Effects(*oldFire).projectile;
    CHECK(shot && shot->speed == 30 && shot->damage == 7);
    const auto oldHeal = legacy.Notify("onHeal", {10});
    CHECK(oldHeal && !oldHeal->proceed && onitaiji::Effects(*oldHeal).effect == "Heal");
    CHECK(!onitaiji::Effects(*oldHeal).projectile);
    CHECK(!legacy.Notify("onBrokenEffect") && !legacy.IsReady());
    CHECK(legacy.LastError().find("cancel pending effects") != std::string::npos);
    legacy.OnStart(body);
    int clip = 12;
    CHECK(legacy.Call("onInvalidClip", {}, [&](const LuaResult& value) {
        return value.Field("clip", clip, 0);
    }) == LuaBehavior::CallStatus::Failed);
    CHECK(clip == 12 && !legacy.IsReady());

    LuaBehavior custom(fixture, onitaiji::PlayerAPI());
    custom.OnStart(body);
    CHECK(custom.Notify("onAttackReceived", {6}));
    const auto interrupted = custom.Notify("onAttackActive", {15});
    CHECK(interrupted && !interrupted->proceed);
    const auto alternate = onitaiji::ReadPlayerSettings(custom, {100, 1.5f});
    CHECK(alternate.maxMp == 60 && alternate.animationSpeed == 2);
    CustomCombatRules(custom);
    CHECK(script.IsReady());

    // 実行エラーが起きたフレームから元の操作に戻す。
    LuaBehavior broken(root / "tests/fixtures/LuaBehavior.lua");
    broken.OnStart(body);
    CHECK(broken.IsReady());
    const auto fallback = onitaiji::ReadPlayerSettings(broken, {5, 2});
    CHECK(fallback.maxMp == 5 && fallback.animationSpeed == 2);
    CHECK(onitaiji::MpRegen(broken, 1, 0, 5, 3) == 3 && broken.IsReady());
    PlayerControls(&broken);
    CHECK(!broken.IsReady());
    CHECK(broken.LastError().find("test input failure") != std::string::npos);
    SpellCancellation();
}
} // namespace tests
