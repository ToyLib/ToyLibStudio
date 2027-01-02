#include "KitCharacter/FootstepSurface.h"
#include "KitGameplay/MovementUtil.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"
#include "TestSupport.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "TestBody.h"
#include "KitGameplay/Spawn/Spawner.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/Combat/CharacterCombat.h"

namespace tests {
namespace {
using namespace toy::kit;

void EventTriggers()
{
    toy::Application app;
    Body player(app);
    EventBus bus;
    bus.Registry().Register({"Test.PlayerDeath"});
    bus.Registry().Register({"Test.Talk"});
    auto* death = player.CreateEventTrigger(bus, {.event = bus.Registry().Make("Test.PlayerDeath"), .once = true});
    int count = 0;
    auto connection = bus.ConnectSlot("Test.PlayerDeath", [&](const Event& event)
    {
        CHECK(event.source.instanceId == player.GetTargetHandle().InstanceId());
        CHECK(event.name == "Test.PlayerDeath");
        ++count;
        CHECK(!death->Fire());
    });
    death->SetEnabled(false);
    CHECK(!death->Fire());
    death->SetEnabled(true);
    CHECK(death->Fire() && count == 0);
    bus.Dispatch();
    CHECK(!death->Fire() && count == 1);
    death->Reset();
    CHECK(death->Fire());
    bus.Dispatch();
    CHECK(count == 2);

    auto* repeat = player.CreateEventTrigger(bus, {.event = bus.Registry().Make("Test.Talk"), .cooldown = 1.0f});
    CHECK(repeat->Fire());
    app.GetActorManager()->Update(0.5f, false);
    CHECK(!repeat->Fire());
    app.GetActorManager()->Update(0.5f, false);
    CHECK(repeat->Fire());
    bus.EndScene();
    repeat->Reset();
    CHECK(!repeat->Fire());
}

void MeleeApproach()
{
    using namespace toy::kit::character;
    CombatPersonality style;
    toy::Application app;
    Body fighter(app), target(app);
    target.SetPosition(Vector3(0, 0, 3));
    MoveTowardPointXZ(fighter, target.GetPosition(), 2.f, .25f, style.AttackStartRange(2.f));
    CHECK(GetDistanceXZ(fighter, target.GetPosition()) == 2.5f);
    style.approachOnAttack = true;
    style.maxApproach = 0.5f;
    MoveTowardPointXZ(fighter, target.GetPosition(), 2.f, .25f, style.AttackStartRange(2.f));
    CHECK(GetDistanceXZ(fighter, target.GetPosition()) == 2.5f);
    CHECK(style.AttackStartRange(3.9f) == style.attackRange);
    style.approachOnAttack = false;
    MoveTowardPointXZ(fighter, target.GetPosition(), 2.f, .25f, style.AttackStartRange(2.f));
    MoveTowardPointXZ(fighter, target.GetPosition(), 2.f, .25f, style.AttackStartRange(2.f));
    CHECK(GetDistanceXZ(fighter, target.GetPosition()) == 2.0f);
    MoveTowardPointXZ(fighter, target.GetPosition(), 8.f, 1.f, 1.5f);
    CHECK(GetDistanceXZ(fighter, target.GetPosition()) == 1.5f);

    style.approachOnAttack = true;
    CHECK(MakeCombatPersonality(CombatStyle::Aggressive, style).ApproachDistance() == 0.5f);
}

void CharacterRoleRequirements()
{
    using namespace toy::kit::character;
    toy::kit::runtime::EventInbox inbox;
    inbox.Push({.name="Character.ExitRequested"});
    for (size_t n = 1; n <= inbox.Capacity; ++n)
        inbox.Push({.name="Attack.Hit", .source={.instanceId=n}, .payload={{"amount", int(n)}}});
    CHECK(inbox.Entries().size() == inbox.Capacity && inbox.contains("Character.ExitRequested"));
    CHECK(inbox.Entries()[1].source.instanceId == 2);
    CHECK(std::get<int64_t>(inbox.Entries().back().payload.at("amount")) == inbox.Capacity);
    inbox.clear();
    CHECK(inbox.Entries().empty());
    struct Case { CharacterRole role; CombatRequirement requirement; };
    for (const auto& [role, requirement] : {
             Case{CharacterRole::None, CombatRequirement::Forbidden},
             Case{CharacterRole::NPC, CombatRequirement::Forbidden},
             Case{CharacterRole::Player, CombatRequirement::Optional},
             Case{CharacterRole::Enemy, CombatRequirement::Required},
             Case{CharacterRole::Companion, CombatRequirement::Required}})
    {
        CHECK(CombatRequirementFor(role) == requirement);
        CharacterDesc c;
        c.id = "Probe";
        c.model = "Probe.gltf";
        c.role = role;
        if (requirement == CombatRequirement::Required)
        {
            c.combat.emplace();
        }
        if (role == CharacterRole::NPC)
        {
            auto base = InteractionSpec::Create(InteractionKind::Talk, "話す");
            CHECK(base.signal == Events::Interaction::Activated && base.itemId.empty() && !base.enabled);
            base.radius = 3.5f;
            base.requireGrounded = true;
            c.interaction = base;
            c.sceneSlots = {{{"Attack.Hit", {{"amount", 3}}, 2}, {SourceKind::Self}},
                            {{"Character.Damaged"}, {SourceKind::Definition, "Momotaro"}}};
            CHECK(ParseCharacter(CharacterJson(c)).sceneSlots == c.sceneSlots);
            c.sceneSlots.clear();
            CHECK(ParseCharacter(CharacterJson(c)).interaction == c.interaction);
            auto rejects = [](auto fn) {
                try { fn(); } catch (const std::invalid_argument&) { return true; }
                return false;
            };
            auto old = nlohmann::json::parse(CharacterJson(c));
            for (const auto* key : {"sourceId", "selfOnly"})
            {
                auto legacy = old;
                legacy["sceneSlots"] = {{{"event","Attack.Hit"}, {key,true}}};
                CHECK(rejects([&] { ParseCharacter(legacy.dump()); }));
            }
            auto oldTransition = old;
            oldTransition["motionTransitions"] = {{{"from", "idle"}, {"to", "run"}, {"blendSec", .2f}, {"speed", 1.f}}};
            CHECK(rejects([&] { ParseCharacter(oldTransition.dump()); }));
            old["interaction"]["talk"] = {{"playerRole","Hero"},{"scenario","Greeting"}};
            CHECK(rejects([&] { ParseCharacter(old.dump()); }));
            c.interaction->radius = -1;
            CHECK(rejects([&] { CharacterJson(c); }));
            c.interaction.reset();
        }
        const auto valid = nlohmann::json::parse(CharacterJson(c));
        const auto loaded = ParseCharacter(valid.dump());
        CHECK(loaded.role == role && loaded.combat.has_value() == c.combat.has_value());
        if (role == CharacterRole::Player)
        {
            c.combat.emplace();
            CHECK(ParseCharacter(CharacterJson(c)).combat.has_value());
            continue;
        }

        // 正しい定義を出発点に、戦闘の有無だけを反転して各経路の診断を比較する。
        if (c.combat)
        {
            c.combat.reset();
        }
        else
        {
            c.combat.emplace();
        }
        auto invalid = valid;
        if (c.combat)
        {
            auto armed = c;
            armed.role = CharacterRole::Enemy;
            invalid["combat"] = nlohmann::json::parse(CharacterJson(armed)).at("combat");
        }
        else
        {
            invalid.erase("combat");
        }
        auto reason = [](auto action) -> std::string {
            try
            {
                action();
            }
            catch (const std::invalid_argument& e)
            {
                return e.what();
            }
            return {};
        };
        const auto error = reason([&] { CharacterJson(c); });
        CHECK(!error.empty());
        CHECK(reason([&] { ParseCharacter(invalid.dump()); }) == error);
        CHECK(reason([&] { MakeCharacterCreateInfo(c); }) == error);
        CHECK(reason([&] { MakeNPCCreateInfo(c); }) == error);
    }
}

void PlayerValidation()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Hero";
    c.model = "Hero.gltf";
    auto reject = [](const CharacterDesc& invalid, const nlohmann::json& input) {
        auto reason = [](auto action) -> std::string {
            try
            {
                action();
            }
            catch (const std::exception& e)
            {
                return e.what();
            }
            return {};
        };
        const auto error = reason([&] { MakeCharacterCreateInfo(invalid); });
        CHECK(!error.empty());
        CHECK(reason([&] { CharacterJson(invalid); }) == error);
        CHECK(reason([&] { ParseCharacter(input.dump()); }) == error);
    };
    for (auto role : {CharacterRole::None, CharacterRole::NPC, CharacterRole::Enemy, CharacterRole::Companion})
    {
        c.role = role;
        if (CombatRequirementFor(role) == CombatRequirement::Required)
        {
            c.combat.emplace();
        }
        auto input = nlohmann::json::parse(CharacterJson(c));
        if (role == CharacterRole::Enemy)
        {
            auto enemy = c;
            enemy.motions.custom["swing"] = 5;
            enemy.combat->windows.push_back({5, .4f, .6f, {"attack"}});
            auto& melee = enemy.AddAction<toy::kit::WindowMeleeDesc>();
            melee.id = "Test.Swing";
            melee.motion = "swing";
            CHECK(ParseCharacter(CharacterJson(enemy)).actions == enemy.actions);
            melee.description = "一歩踏み込む";
            melee.approach = toy::kit::MeleeApproach{1.25f, 1.f, .5f};
            const auto savedMelee = CharacterJson(enemy);
            CHECK(ParseCharacter(savedMelee).actions == enemy.actions);
            auto attacker = enemy;
            attacker.actions.emplace_back(toy::kit::AreaAttackDesc{"Test.Area", "swing"});
            auto invalidArea = nlohmann::json::parse(CharacterJson(attacker));
            invalidArea["actionDefinitions"][1]["settings"]["activation"] =
                attacker.FindAction<toy::kit::AreaAttackDesc>()->activation = 1.f;
            reject(attacker, invalidArea);
            auto support = enemy;
            support.role = CharacterRole::Companion;
            support.actions.emplace_back(toy::kit::CombatHealDesc{"Test.Aid", "swing"});
            auto invalidHeal = nlohmann::json::parse(CharacterJson(support));
            invalidHeal["actionDefinitions"][1]["settings"]["resource"] =
                support.FindAction<toy::kit::CombatHealDesc>()->resource = "Unknown";
            reject(support, invalidHeal);
            auto player = c;
            player.role = CharacterRole::Player;
            player.actions.emplace_back(toy::kit::ApplyEffectDesc{"Test.Pulse", "Test.Magnet", "磁石"});
            const auto encodedEffect = CharacterJson(player);
            CHECK(ParseCharacter(encodedEffect).actions == player.actions);
            auto invalidEffect = nlohmann::json::parse(encodedEffect);
            invalidEffect["actionDefinitions"][0]["settings"]["effect"] =
                player.FindAction<toy::kit::ApplyEffectDesc>()->effect = "";
            reject(player, invalidEffect);
            auto performer = enemy;
            performer.actions.emplace_back(toy::kit::PresetActionDesc{"Test.Dynamic", "PlayMotion"});
            performer.actions.emplace_back(toy::kit::PlayMotionDesc{
                "Test.Fixed", "swing", "再生", toy::kit::MotionPlayback{.2f, .3f, true}});
            performer.actions.emplace_back(toy::kit::PlayMotionDesc{
                "Test.Roar", "swing", "咆哮", toy::kit::TargetedMotion{}});
            const auto encodedPlay = CharacterJson(performer);
            CHECK(ParseCharacter(encodedPlay).actions == performer.actions);
            auto invalidPlay = nlohmann::json::parse(encodedPlay);
            auto& fixed = std::get<toy::kit::PlayMotionDesc>(performer.actions[2]);
            invalidPlay["actionDefinitions"][2]["settings"]["blendOut"] =
                std::get<toy::kit::MotionPlayback>(fixed.mode).blendOut = -1.f;
            reject(performer, invalidPlay);
            auto jumper = enemy;
            auto& leap = jumper.AddAction<toy::kit::LeapAttackDesc>();
            leap.id = "Test.Leap";
            leap.motion = "swing";
            leap.description = "跳び込み";
            leap.startRange = 6.5f;
            leap.approach = {2.f, 4.f, .25f};
            const auto encodedLeap = CharacterJson(jumper);
            CHECK(ParseCharacter(encodedLeap).actions == jumper.actions);
            auto invalidLeap = nlohmann::json::parse(encodedLeap);
            auto& settings = invalidLeap["actionDefinitions"][1]["settings"];
            settings["startRange"] = leap.startRange = 0.f;
            reject(jumper, invalidLeap);
            settings["startRange"] = leap.startRange = 7.f;
            settings["approach"]["maxDistance"] = leap.approach.maxDistance = -1.f;
            reject(jumper, invalidLeap);
            settings["approach"]["maxDistance"] = leap.approach.maxDistance = 3.f;
            settings["motion"] = leap.motion = "idle";
            reject(jumper, invalidLeap);
            auto invalidStep = nlohmann::json::parse(savedMelee);
            invalidStep["actionDefinitions"][0]["settings"]["approach"]["returnRatio"] =
                melee.approach->returnRatio = 1.1f;
            reject(enemy, invalidStep);
            CHECK(!toy::kit::MeleeApproach{.maxDistance = 0.f}.Valid());
            CHECK(!toy::kit::MeleeApproach{.stopDistance = -1.f}.Valid());
            CHECK(!toy::kit::MeleeApproach{.maxDistance = INFINITY}.Valid());

            auto fighter = c;
            fighter.AddAction<toy::kit::RushDesc>().speed = 22.f;
            fighter.AddAction<toy::kit::ProjectileAttackDesc>().projectile = "Arrow";
            fighter.motions.projectileAttack = 3;
            auto& dodge = fighter.AddAction<toy::kit::DodgeDesc>();
            dodge.id = "Test.Backstep";
            dodge.motion = "idle";
            dodge.invulnerable = toy::kit::DodgeWindow{.03f, .15f};
            auto& guard = fighter.AddAction<toy::kit::GuardDesc>();
            guard.id = "Test.Shield";
            guard.motion = "idle";
            guard.angleDeg = 95.f;
            guard.reduction = .5f;
            guard.startup = 0.f;
            auto& cast = fighter.AddAction<toy::kit::CastDesc>();
            cast.id = "Test.Cast";
            cast.projectile = "Arrow";
            cast.waves = 3;
            cast.interval = .4f;
            auto& beam = fighter.AddAction<toy::kit::CastDesc>();
            beam.id = "Test.Beam";
            beam.effect = "Test.Light";
            beam.waves = 0;
            beam.timing = toy::kit::CastMotion{"idle", .2f, .8f, 0.f, true};
            const auto encoded = CharacterJson(fighter);
            const auto decoded = ParseCharacter(encoded);
            CHECK(decoded.actions == fighter.actions);
            auto invalidCast = fighter;
            auto inputCast = nlohmann::json::parse(encoded);
            inputCast["actionDefinitions"][4]["settings"]["timing"]["interval"] =
                invalidCast.FindAction<toy::kit::CastDesc>()->interval = 0.f;
            reject(invalidCast, inputCast);
            auto invalidGuard = fighter;
            auto inputGuard = nlohmann::json::parse(encoded);
            inputGuard["actionDefinitions"][3]["settings"]["angleDeg"] =
                invalidGuard.FindAction<toy::kit::GuardDesc>()->angleDeg = 361.f;
            reject(invalidGuard, inputGuard);
            CHECK(!toy::kit::GuardDesc{.reduction = 0.f}.ValidSettings());
            CHECK(!toy::kit::GuardDesc{.startup = -1.f}.ValidSettings());
            auto invalidDodge = fighter;
            auto inputDodge = nlohmann::json::parse(encoded);
            inputDodge["actionDefinitions"][2]["settings"]["invulnerable"]["end"] =
                invalidDodge.FindAction<toy::kit::DodgeDesc>()->invulnerable->end = .3f;
            reject(invalidDodge, inputDodge);
            auto invalidRush = fighter;
            auto inputRush = nlohmann::json::parse(encoded);
            inputRush["actionDefinitions"][0]["settings"]["speed"] = invalidRush.FindAction<toy::kit::RushDesc>()->speed = 0;
            reject(invalidRush, inputRush);
            auto invalidShot = fighter;
            auto inputShot = nlohmann::json::parse(encoded);
            inputShot["actionDefinitions"][1]["settings"]["count"] = invalidShot.FindAction<toy::kit::ProjectileAttackDesc>()->count = 10;
            reject(invalidShot, inputShot);
            invalidShot = fighter;
            inputShot = nlohmann::json::parse(encoded);
            inputShot["actionDefinitions"][1]["settings"]["airborne"] = invalidShot.FindAction<toy::kit::ProjectileAttackDesc>()->airborne = true;
            reject(invalidShot, inputShot);
            auto air = c;
            air.flight.emplace().height = 3.f;
            air.motions.takeOff = 2;
            air.motions.hover = 3;
            air.motions.glide = 4;
            air.motions.land = 9;
            auto saved = CharacterJson(air);
            CHECK(ParseCharacter(saved).flight == air.flight);
            auto bad = nlohmann::json::parse(saved);
            bad["flight"]["riseSpeed"] = air.flight->riseSpeed = 0;
            reject(air, bad);
            air.flight->riseSpeed = 5;
            air.motions.land.reset();
            bad = nlohmann::json::parse(saved);
            bad["motions"].erase("land");
            reject(air, bad);
        }
        input["player"] = nlohmann::json::object();
        auto invalid = c;
        invalid.player.emplace();
        reject(invalid, input);
    }
    c.role = CharacterRole::Player;
    auto input = nlohmann::json::parse(CharacterJson(c));
    auto invalid = c;
    input["motions"]["idle"] = invalid.motions.idle = -1;
    reject(invalid, input);
    invalid = c;
    input = nlohmann::json::parse(CharacterJson(c));
    input["motions"]["jump"] = -1;
    invalid.motions.jump = -1;
    reject(invalid, input);
    input = nlohmann::json::parse(CharacterJson(c));
    c.motionTransitions = {{"idle", "run", -.1f}};
    input["motionTransitions"] = {{{"from", "idle"}, {"to", "run"}, {"blendSec", -.1f}}};
    reject(c, input);
    input["motionTransitions"][0]["blendSec"] = c.motionTransitions[0].blendSec = 0.f;
    input["motionSpeeds"]["run"] = c.motionSpeeds["run"] = 0.f;
    reject(c, input);
    c.motionSpeeds.clear();
    input.erase("motionSpeeds");
    c.motionTransitions.clear();
    input.erase("motionTransitions");
    input["player"]["lockOn"]["breakDistance"] = c.player.emplace().breakDistance = 0;
    reject(c, input);
    input["player"]["lockOn"] = {{"lostGraceSec", 6}};
    c.player.emplace().lostGraceSec = 6;
    reject(c, input);
}

void CharacterGroundPose()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.stateGraph = "Idle";
    c.id = "Slope";
    c.model = "Slope.gltf";
    c.motions.idle = 3;
    CHECK(!c.enableGroundPose);
    for (auto role : {CharacterRole::NPC, CharacterRole::Player})
    {
        c.role = role;
        if (role == CharacterRole::Player)
        {
            c.motions.idle = 7;
        }
        for (bool enabled : {false, true})
        {
            c.enableGroundPose = enabled;
            auto json = nlohmann::json::parse(CharacterJson(c));
            const auto loaded = ParseCharacter(json.dump());
            const auto body = role == CharacterRole::NPC ? MakeNPCCreateInfo(loaded) : MakePlayerCreateInfo(loaded);
            CHECK(body.enableGroundPose == enabled);
            CHECK(body.idleClip == (role == CharacterRole::NPC ? 3 : 7));
        }
    }
}

void CharacterAppearanceAndVision()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    CHECK(c.vision.fov == 60 && c.vision.distance == 15 && c.vision.nearDistance == 4 && !c.vision.requireLOS);
    CHECK(c.appearance.nameHeight == 4);
    c.appearance = AppearanceDesc{.nameHeight = 3.5f};
    c.appearance.lights = {{.bone = "hand_R", .light = {.name = "Torch"}},
                           {.light = {.name = "Beam", .type = LocalLightType::Spot}}};
    c.vision = VisionDesc{.fov = 90, .distance = 40, .nearDistance = 20, .requireLOS = true};

    const auto json = nlohmann::json::parse(CharacterJson(c));
    const nlohmann::json vision = {{"fov", 90}, {"distance", 40}, {"nearDistance", 20}, {"requireLOS", true}};
    CHECK(json.at("vision") == vision);
    CHECK(json.at("appearance").at("nameHeight") == 3.5f);
    for (const auto& body : {MakeNPCCreateInfo(c), MakeNPCCreateInfo(ParseCharacter(json.dump()))})
    {
        CHECK(body.visionFovDeg == 90 && body.visionMaxDist == 40);
        CHECK(body.visionNearDist == 20 && body.visionRequireLOS);
        CHECK(body.lights == c.appearance.lights);
        CHECK(body.nameBoard.height == 3.5f);
    }
}

void CharacterBodyDefaults()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Guide";
    c.model = "Guide.gltf";
    c.role = CharacterRole::NPC;
    const auto full = CharacterJson(c);
    auto input = nlohmann::json::parse(full);
    for (const auto* key : {"scale", "yaw", "appearance", "body", "vision"})
    {
        input.erase(key);
    }
    CHECK(CharacterJson(ParseCharacter(input.dump())) == full);
    const CharacterCreateInfo raw;
    CHECK(raw.visionFovDeg == c.vision.fov && raw.visionMaxDist == c.vision.distance);
    CHECK(raw.visionNearDist == c.vision.nearDistance && raw.visionRequireLOS == c.vision.requireLOS);

    input["yaw"] = c.yaw = 0;
    input["appearance"] = {{"nameHeight", 0}};
    c.appearance.nameHeight = 0;
    input["vision"] = {{"nearDistance", 0}, {"requireLOS", true}};
    c.vision.nearDistance = 0;
    c.vision.requireLOS = true;
    c.body.scale = {.5f, 1, .25f};
    input["body"] = {{"scale", c.body.scale}};
    const auto loaded = ParseCharacter(input.dump());
    CHECK(CharacterJson(loaded) == CharacterJson(c));
    CHECK(ParseCharacter(CharacterJson(loaded)).appearance.nameHeight == 0);
    for (const auto& info : {MakeNPCCreateInfo(c), MakeNPCCreateInfo(loaded)})
    {
        CHECK(info.yawOffsetDeg == 0 && info.scale == 1 && info.nameBoard.height == 0);
        CHECK(info.visionFovDeg == 60 && info.visionMaxDist == 15 && info.visionNearDist == 0 && info.visionRequireLOS);
        CHECK(info.colliderScale.x == .5f && info.colliderScale.z == .25f && info.colliderOffset.y == 0);
    }
}

void CharacterBodyValidation()
{
    using namespace toy::kit::character;
    CharacterDesc valid;
    valid.id = "Guide";
    valid.model = "Guide.gltf";
    valid.role = CharacterRole::NPC;
    const auto original = nlohmann::json::parse(CharacterJson(valid));
    auto reason = [](auto action) -> std::string {
        try
        {
            action();
        }
        catch (const std::exception& e)
        {
            return e.what();
        }
        return {};
    };
    for (const auto* path : {"/typo", "/body/typo", "/vision/typo", "/appearance/typo", "/motions/typo"})
    {
        auto invalid = original;
        invalid[nlohmann::json::json_pointer(path)] = 1;
        CHECK(reason([&] { ParseCharacter(invalid.dump()); }).find("typo") != std::string::npos);
    }
    CHECK(original.at("turnSpeedDegPerSec") == 720.f && !original.contains("movement"));
    for (auto role : {CharacterRole::NPC, CharacterRole::Enemy, CharacterRole::Companion})
    {
        auto defaults = valid;
        defaults.role = role;
        if (role != CharacterRole::NPC) defaults.combat.emplace();
        const auto parsed = ParseCharacter(CharacterJson(defaults));
        CHECK(parsed.UsesAgentMovement() && parsed.turnSpeedDegPerSec == 720.f);
        CHECK(MakeCharacterCreateInfo(parsed).control == CharacterCreateInfo::Control::Agent);
    }
    for (auto role : {CharacterRole::None, CharacterRole::Player})
    {
        auto other = valid;
        other.role = role;
        auto encoded = nlohmann::json::parse(CharacterJson(other));
        CHECK(!other.UsesAgentMovement() && !encoded.contains("turnSpeedDegPerSec"));
        encoded["turnSpeedDegPerSec"] = 720.f;
        CHECK(!reason([&] { ParseCharacter(encoded.dump()); }).empty());
    }
    auto configured = original;
    for (float speed : {0.f, 180.5f})
    {
        configured["turnSpeedDegPerSec"] = speed;
        const auto parsed = ParseCharacter(configured.dump());
        CHECK(parsed.turnSpeedDegPerSec == speed && MakeNPCCreateInfo(parsed).turnSpeedDegPerSec == speed);
        CHECK(ParseCharacter(CharacterJson(parsed)) == parsed);
    }
    configured["movement"] = {{"type", "Agent"}, {"turnSpeed", 720}};
    CHECK(!reason([&] { ParseCharacter(configured.dump()); }).empty());
    configured = original;
    for (const auto& invalid : nlohmann::json::array({true, "fast", nullptr}))
    {
        configured["turnSpeedDegPerSec"] = invalid;
        CHECK(!reason([&] { ParseCharacter(configured.dump()); }).empty());
    }
    auto glowing = valid;
    glowing.invulnerableDuringAttack = true;
    glowing.appearance.invulnerableGlowColor = {.125f, .75f, .5f};
    const auto savedGlow = ParseCharacter(CharacterJson(glowing));
    CHECK(savedGlow == glowing);
    const auto info = MakeNPCCreateInfo(savedGlow);
    CHECK(info.invulnerableDuringAttack && info.invulnerableGlowColor.y == .75f);
    auto arbitrary = original;
    arbitrary["parameters"]["typo"] = 42;
    CHECK(ParseCharacter(arbitrary.dump()).parameters.GetInt("typo") == 42);
    auto reject = [&](auto change) {
        auto c = valid;
        auto input = original;
        change(c, input);
        const auto message = reason([&] { MakeNPCCreateInfo(c); });
        CHECK(!message.empty());
        CHECK(reason([&] { CharacterJson(c); }) == message);
        CHECK(reason([&] { ParseCharacter(input.dump()); }) == message);
    };
    reject([](auto& c, auto& j) {
        j["turnSpeedDegPerSec"] = c.turnSpeedDegPerSec = -1.f;
    });
    reject([](auto& c, auto& j) {
        c.role = CharacterRole::Player;
        j["role"] = "Player";
        j["turnSpeedDegPerSec"] = c.turnSpeedDegPerSec = 360.f;
    });
    reject([](auto& c, auto& j) { j["scale"] = c.scale = 0; });
    reject([](auto& c, auto& j) { j["yaw"] = c.yaw = 181; });
    reject([](auto& c, auto& j) { j["body"]["offset"][1] = c.body.offset[1] = 21; });
    reject([](auto& c, auto& j) { j["body"]["scale"][2] = c.body.scale[2] = 0; });
    reject([](auto& c, auto& j) { j["vision"]["fov"] = c.vision.fov = 181; });
    reject([](auto& c, auto& j) { j["vision"]["distance"] = c.vision.distance = 0; });
    reject([](auto& c, auto& j) { j["vision"]["nearDistance"] = c.vision.nearDistance = -1; });
    reject([](auto& c, auto& j) {
        c.appearance.invulnerableGlowColor[0] = 1.1f;
        j["appearance"]["invulnerableGlowColor"] = c.appearance.invulnerableGlowColor;
    });
    reject([](auto& c, auto& j) { j["appearance"]["nameHeight"] = c.appearance.nameHeight = -6; });

    valid.vision.distance = std::numeric_limits<float>::quiet_NaN();
    CHECK(!reason([&] { MakeNPCCreateInfo(valid); }).empty());
}

void CharacterCombatSettings()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Hero";
    c.model = "Hero.gltf";
    c.role = CharacterRole::Player;
    CHECK(!c.combat && c.parameters.values.empty());
    const auto peaceful = nlohmann::json::parse(CharacterJson(c));
    CHECK(!peaceful.contains("combat"));
    const auto loaded = ParseCharacter(peaceful.dump());
    CHECK(!loaded.combat.has_value());
    const auto player = MakePlayerCreateInfo(loaded);
    CHECK(player.hitboxes.empty());
    c.parameters.SetInt("maxHp", 42);
    CHECK(MakePlayerCreateInfo(c).parameters == c.parameters);
    c.role = CharacterRole::NPC;
    CHECK(MakeNPCCreateInfo(c).parameters == c.parameters);

    c.role = CharacterRole::Player;
    c.combat.emplace();
    auto standard = nlohmann::json::parse(CharacterJson(c));
    standard["combat"] = nlohmann::json::object();
    const auto fromEmpty = ParseCharacter(standard.dump());
    CHECK(CharacterJson(fromEmpty) == CharacterJson(c));
    for (const auto& body : {MakePlayerCreateInfo(c), MakePlayerCreateInfo(fromEmpty)})
    {
        CHECK(!body.hitboxes.empty() && body.hitParameters.values.empty());
        CHECK(body.hitboxes.front().box.offset[2] == .6f && body.hitboxes.front().box.scale[0] == .6f);
        CHECK(body.knockback.enabled && body.knockback.distance == 1.2f && body.knockback.duration == .15f);
    }
    c.hurtboxes.push_back({.id = "head", .bone = "Head", .damageMultiplier = 2.f});
    c.combat->hitboxes.push_back({.id = "club", .bone = "Kanabo"});
    c.combat->windows = {{3, .1f, .3f, {"attack", "club"}}, {3, .4f, .6f, {"club"}}};
    const auto restored = ParseCharacter(CharacterJson(c));
    CHECK(restored.hurtboxes == c.hurtboxes && restored.combat == c.combat);
    const auto info = MakePlayerCreateInfo(restored);
    CHECK(info.windows == c.combat->windows && info.hurtboxes == c.hurtboxes);
    c.combat->hitParameters = {{"force", 17}, {"fire", -2}};
    c.combat->hitboxes.front().box.offset[2] = 1.5f;
    const auto json = nlohmann::json::parse(CharacterJson(c));
    CHECK(!json.at("combat").contains("enabled"));
    for (const auto& body : {MakePlayerCreateInfo(c), MakePlayerCreateInfo(ParseCharacter(json.dump()))})
    {
        CHECK(body.parameters == c.parameters && body.hitParameters == c.combat->hitParameters);
        CHECK(!body.hitboxes.empty() && body.hitboxes.front().box.offset[2] == 1.5f);
    }
}

void EditMotionSpeeds()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Runner";
    c.model = "Runner.gltf";
    c.role = CharacterRole::Player;
    const auto defaults = c;
    CHECK(GetMotionSpeed(c, "idle") == 1.f);
    SetMotionSpeed(c, "idle", .5f);
    CHECK(GetMotionSpeed(c, "battleIdle") == .5f);
    SetMotionSpeed(c, "battleIdle", .75f);
    CHECK(c.motionSpeeds.size() == 1 && c.motionSpeeds.at("idle") == .75f);
    SetMotionClip(c, "battleIdle", 16);
    CHECK(GetMotionSpeed(c, "battleIdle") == 1.f);
    SetMotionSpeed(c, "battleIdle", 1.25f);
    SetMotionClip(c, "battleIdle", std::nullopt);
    CHECK(GetMotionSpeed(c, "battleIdle") == .75f && c.motionSpeeds.size() == 1);

    SetMotionClip(c, "wave", 17);
    SetMotionSpeed(c, "wave", .6f);
    SetMotionClip(c, "wave", 18);
    CHECK(ResolveMotionSpeeds(c).at(18) == .6f);
    SetMotionClip(c, "wave", 3);
    CHECK(GetMotionSpeed(c, "wave") == .75f);
    SetMotionSpeed(c, "wave", 1.f);
    CHECK(c.motionSpeeds.empty());
    SetMotionClip(c, "wave", 17);
    SetMotionSpeed(c, "wave", .8f);
    CHECK(ParseCharacter(CharacterJson(c)).motionSpeeds == c.motionSpeeds);
    SetMotionClip(c, "wave", std::nullopt);
    CHECK(c.motionSpeeds.empty() && !c.motions.custom.contains("wave"));

    const auto rejected = [&](auto edit)
    {
        const auto before = c;
        try
        {
            edit();
        }
        catch (const std::invalid_argument&)
        {
            return c == before;
        }
        return false;
    };
    CHECK(rejected([&] { SetMotionSpeed(c, "wave", .5f); }));
    CHECK(rejected([&] { SetMotionSpeed(c, "idle", 0.f); }));
    CHECK(rejected([&] { SetMotionClip(c, "idle", -1); }));
    CHECK(rejected([&] { SetMotionClip(c, "custom", 0); }));
    SetMotionClip(c, "idle", 0);
    SetMotionSpeed(c, "idle", .4f);
    c.motionTransitions.push_back({"idle", "run", .2f});
    ResetMotionAssignments(c, defaults);
    CHECK(c == defaults);
}

void CharacterMotionAssignments()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Runner";
    c.model = "Runner.gltf";
    c.role = CharacterRole::Player;
    CHECK(c.motions.idle == 3 && c.ResolveMotions().flee == 9);
    CHECK(c.ResolveMotions().idle == 3 && c.ResolveMotions().run == 9);
    c.player.emplace();
    c.motionSpeeds = {{"battleIdle", .75f}, {"idle", 1.5f}};
    c.motionTransitions = {{"idle", "battleIdle", .25f}, {"battleIdle", "idle", 0.f}};
    c.motions = {.idle = 17, .battleIdle = 16, .walk = 6, .run = 11, .jump = 4, .flee = 6,
                 .attack = 13, .lockOnMove = 19, .hitReact = 2, .death = 0};
    const auto json = nlohmann::json::parse(CharacterJson(c));
    CHECK(json.at("motions").size() == 10 && !json.at("player").contains("motions"));
    const auto player = ParseCharacter(json.dump());
    CHECK(player.motionTransitions == c.motionTransitions);
    const auto rules = MakePlayerCreateInfo(player).motionTransitions;
    CHECK(rules.size() == 2 && rules[0].from == 17 && rules[0].to == 16);
    CHECK(rules[0].blendSec == .25f && player.motionSpeeds == c.motionSpeeds);
    const auto speeds = MakePlayerCreateInfo(player).motionSpeeds;
    CHECK(speeds.at(16) == .75f && speeds.at(17) == 1.5f);
    auto invalidSpeed = player;
    invalidSpeed.motionSpeeds["missing"] = 2.f;
    CHECK(!ValidMotions(invalidSpeed, 20));
    invalidSpeed.motions.custom["missing"] = 16;
    CHECK(!ValidMotions(invalidSpeed, 20));
    auto invalidRule = player;
    invalidRule.motionTransitions.push_back({"idle", "battleIdle", .1f});
    CHECK(!ValidMotions(invalidRule, 20));
    invalidRule.motionTransitions.back().to = "missing";
    CHECK(!ValidMotions(invalidRule, 20));
    invalidRule.motionTransitions.back().to = "idle";
    CHECK(!ValidMotions(invalidRule, 20));
    CHECK(player.motions == c.motions && MakePlayerCreateInfo(player).idleClip == 17);
    CHECK(!ValidMotions(player, 19) && ValidMotions(player, 20));
    CHECK(ResolveMotionClips(player).at("idle") == 17);
    CHECK(ResolveMotionClips(player).at("jump") == 4);
    CHECK(ResolveMotionClips(player).at("battleIdle") == 16);
    c.motions.custom["wave"] = 20;
    c.motionSpeeds["wave"] = .8f;
    const auto saved = ParseCharacter(CharacterJson(c));
    CHECK(ResolveMotionClips(saved).at("wave") == 20);
    CHECK(ResolveMotionSpeeds(saved).at(20) == .8f);
    c.motionSpeeds.erase("wave");
    CHECK(!ValidMotions(saved, 20) && ValidMotions(saved, 21));
    CHECK(!ValidCustomMotionKey("idle") && !ValidCustomMotionKey("jump") && !ValidCustomMotionKey(""));
    c.motions.custom.clear();

    c.player.reset();
    c.role = CharacterRole::NPC;
    const auto peaceful = ParseCharacter(CharacterJson(c));
    CHECK(!peaceful.player && MakeNPCCreateInfo(peaceful).idleClip == 17);
}

void SharedMotionTable()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.id = "Hero";
    c.model = "Hero.gltf";
    c.role = CharacterRole::Player;
    c.motions = {.idle = 5, .walk = 6, .run = 7, .attack = 8, .hitReact = 10, .death = 11};
    auto& table = c.motions;
    for (const auto role : {CharacterRole::Player, CharacterRole::NPC, CharacterRole::Companion, CharacterRole::Enemy})
    {
        c.role = role;
        if (CombatRequirementFor(role) == CombatRequirement::Required)
        {
            c.combat.emplace();
        }
        const auto clips = c.ResolveMotions();
        CHECK(clips.battleIdle == 5 && clips.jump == 5 && clips.combatObserve == 5);
        CHECK(clips.wander == 6 && clips.chase == 7 && clips.lockOnMove == 7);
        CHECK(ParseCharacter(CharacterJson(c)).motions == table);
    }
    c.role = CharacterRole::Player;
    c.combat.reset();
    table.strafe = 9;
    CHECK(c.ResolveMotions().lockOnMove == 9);
    for (const auto& binding : MotionBindings)
    {
        auto& setting = table.*binding.setting;
        const auto previous = setting;
        setting = 0;
        const auto loaded = ParseCharacter(CharacterJson(c));
        CHECK(loaded.motions.*binding.setting == 0);
        CHECK(loaded.ResolveMotions().*binding.member == 0);
        CHECK(ResolveMotionClips(loaded).at(binding.key) == 0);
        CHECK(!ValidCustomMotionKey(binding.key));
        setting = previous;
    }
    table.jump = 14;
    CHECK(!ValidMotions(c, 14) && ValidMotions(c, 15));
    table.jump.reset();
    table.idle = 1;
    CHECK(c.ResolveMotions().jump == 1);
    CHECK(!nlohmann::json::parse(CharacterJson(c)).at("motions").contains("jump"));

    auto input = nlohmann::json::parse(CharacterJson(c));
    auto rejects = [](auto action) {
        try
        {
            action();
            return false;
        }
        catch (const std::exception&)
        {
            return true;
        }
    };
    for (const auto& invalid : {nlohmann::json(-1), nlohmann::json(1.5), nlohmann::json(nullptr)})
    {
        input["motions"]["jump"] = invalid;
        CHECK(rejects([&] { ParseCharacter(input.dump()); }));
    }
    input = nlohmann::json::parse(CharacterJson(c));
    input["player"]["motions"] = {{"jump", 0}};
    CHECK(rejects([&] { ParseCharacter(input.dump()); }));
    table.jump = -1;
    CHECK(rejects([&] { MakePlayerCreateInfo(c); }));
    CHECK(rejects([&] { CharacterJson(c); }));
}

void CharacterFootsteps()
{
    constexpr FootstepArea areas[] = {{"Tile", 0, 1, 2, 1, true}, {"Sand", 0, 0, 4, 4}};
    CHECK(FootstepSurfaceAt(areas, Vector3(0, 0, 1), "Grass") == "Tile");
    CHECK(FootstepSurfaceAt(areas, Vector3(2, 0, 2), "Grass") == "Sand");
    CHECK(FootstepSurfaceAt(areas, Vector3(5, 0, 0), "Grass") == "Grass");
    constexpr FootstepSounds sounds[] = {{"Tile", "left.wav", "right.wav"}};
    CHECK(SelectFootstep(sounds, "Tile", 0, "") == "left.wav");
    CHECK(SelectFootstep(sounds, "Tile", 1, "") == "right.wav");
    CHECK(SelectFootstep(sounds, "Sand", 0, "base.wav") == "base.wav");
    using namespace toy::kit::character;
    CharacterDesc c;
    c.stateGraph = "Idle";
    c.id = "Test";
    c.model = "Test.gltf";
    c.footstepSound = "SE/Walk.wav";
    c.footstepVolume = 0.8f;
    for (auto role : {CharacterRole::Player, CharacterRole::NPC, CharacterRole::Companion})
    {
        c.role = role;
        if (role == CharacterRole::NPC)
        {
            c.combat.reset();
        }
        else
        {
            c.combat.emplace();
        }
        auto data = nlohmann::json::parse(CharacterJson(c));
        const auto loaded = ParseCharacter(data.dump());
        CHECK(loaded.footstepSound == c.footstepSound);
        CHECK(loaded.footstepVolume == c.footstepVolume);
        const auto createInfo = role == CharacterRole::NPC ? MakeNPCCreateInfo :
                                role == CharacterRole::Player ? MakePlayerCreateInfo : MakeCompanionCreateInfo;
        const CharacterCreateInfo body = createInfo(loaded);
        const auto direct = createInfo(c);
        CHECK(body.model == direct.model && body.idleClip == direct.idleClip);
        CHECK((body.control == CharacterCreateInfo::Control::Player) == (role == CharacterRole::Player));
        CHECK(body.control == direct.control && body.colliderFlags == direct.colliderFlags);
        CHECK(body.parameters == direct.parameters && body.hitboxes == direct.hitboxes);
        CHECK(body.footstepSound == c.footstepSound);
        CHECK(body.footstepVolume == c.footstepVolume);
        if (role == CharacterRole::NPC)
        {
            CHECK(body.enableVision);
            CHECK(body.visionMaxDist == loaded.vision.distance);
            CHECK(body.control == CharacterCreateInfo::Control::Agent && !body.enableLockOnCombat);
            CHECK(body.hitboxes.empty());
        }
    }
}

void HitStopTiming()
{
    toy::kit::detail::CharacterCombat combat;
    CHECK(!combat.IsHitStopping());
    combat.StartHitStop(0.25f);
    combat.StartHitStop(0.5f);
    combat.StartHitStop(0.125f);
    CHECK(combat.ConsumeHitStop(0.25f) == 0.0f);
    CHECK(combat.IsHitStopping());
    CHECK(combat.ConsumeHitStop(0.375f) == 0.125f);
    CHECK(!combat.IsHitStopping());
    combat.StartHitStop(0.25f);
    CHECK(combat.ConsumeHitStop(0.25f) == 0.0f);
    CHECK(!combat.IsHitStopping());
}

void KnockbackMotion()
{
    toy::kit::detail::CharacterCombat combat;
    combat.StartKnockback(Vector3(0, 1, 0), 4, 1);
    CHECK(!combat.IsKnockedBack());
    combat.StartKnockback(Vector3(2, 5, 0), 4, 1);
    CHECK(combat.AdvanceKnockback(0).LengthSq() == 0);
    const auto first = combat.AdvanceKnockback(0.5f);
    CHECK(first.x == 3 && first.y == 0 && first.z == 0);
    CHECK(combat.IsKnockedBack());
    CHECK(combat.AdvanceKnockback(1).x == 1);
    CHECK(!combat.IsKnockedBack());

    combat.StartKnockback(Vector3::UnitZ, 4, 1);
    combat.StopKnockback();
    CHECK(combat.AdvanceKnockback(1).LengthSq() == 0);
}

void AttackKnockback()
{
    using namespace toy::kit::character;
    CharacterDesc c;
    c.stateGraph = "Idle";
    c.id = "Test";
    c.model = "Test.gltf";
    c.role = CharacterRole::Enemy;
    c.combat.emplace().knockback = {false, 3.0f, 0.3f};
    auto data = nlohmann::json::parse(CharacterJson(c));
    const auto disabled = MakeCharacterCreateInfo(ParseCharacter(data.dump()));
    CHECK(!disabled.knockback.enabled);
    CHECK(disabled.knockback.distance == 3.0f);
    CHECK(disabled.knockback.duration == 0.3f);

    data["combat"]["knockback"]["enabled"] = true;
    const auto enabled = MakeCharacterCreateInfo(ParseCharacter(data.dump()));
    toy::Application app;
    Body attacker(app);
    auto* hitbox = attacker.AddCollider(0, toy::C_HITBOX);
    hitbox->SetKnockback(enabled.knockback);
    CHECK(hitbox->GetKnockback().enabled);
    CHECK(hitbox->GetKnockback().distance == 3.0f);
    CHECK(hitbox->GetKnockback().duration == 0.3f);

    auto error = [](auto action) -> std::string {
        try
        {
            action();
        }
        catch (const std::runtime_error& e)
        {
            return e.what();
        }
        return {};
    };
    auto reject = [&](auto change) {
        auto invalid = c;
        auto json = nlohmann::json::parse(CharacterJson(c));
        change(*invalid.combat, json["combat"]);
        const auto message = error([&] { MakeCharacterCreateInfo(invalid); });
        CHECK(!message.empty());
        CHECK(error([&] { CharacterJson(invalid); }) == message);
        CHECK(error([&] { ParseCharacter(json.dump()); }) == message);
    };
    reject([](CombatDesc& combat, auto& json) {
        json["hitboxes"][0]["id"] = combat.hitboxes.front().id = "body";
    });
    reject([](CombatDesc& combat, auto& json)
    {
        combat.windows = {{1, 0.f, 1.f, {"missing"}}};
        json["windows"] = {{{"clip", 1}, {"start", 0.f}, {"end", 1.f}, {"hitboxes", {"missing"}}}};
    });
    reject([](CombatDesc& combat, auto& json)
    {
        json["knockback"]["duration"] = combat.knockback.duration = 0.f;
    });
    reject([](CombatDesc& combat, auto& json) {
        json["knockback"]["distance"] = combat.knockback.distance = 21.f;
    });
    reject([](CombatDesc& combat, auto& json) {
        json["hitboxes"][0]["box"]["offset"][1] = combat.hitboxes.front().box.offset[1] = -21.f;
    });
    reject([](CombatDesc& combat, auto& json) {
        json["hitboxes"][0]["box"]["scale"][2] = combat.hitboxes.front().box.scale[2] = 0.f;
    });
}

void PhaseSpawnSlots()
{
    struct Agent
    {
        Body body;
        explicit Agent(toy::Application& app) : body(app) {}
        Body& GetBody() { return body; }
        void Update(float) {}
    };
    toy::Application app;
    SpawnGroup<Agent> group;
    Body* live = nullptr;
    int count = 0;
    Spawner<Agent> spawner(2.f,[&](Vector3) {
        auto agent = std::make_unique<Agent>(app);
        live = &agent->body;
        ++count;
        return agent;
    });
    spawner.AddPoint({});
    spawner.SetState(SpawnerState::Inactive);
    spawner.Update(10,group);
    CHECK(!live);
    spawner.SetState(SpawnerState::Active);
    spawner.Update(0,group);
    CHECK(count == 1);
    spawner.SetState(SpawnerState::Paused);
    CHECK(!live->IsDespawned());
    live->Despawn();
    spawner.Update(10,group);
    spawner.SetState(SpawnerState::Active);
    spawner.Update(1,group);
    CHECK(count == 1);
    spawner.Update(1,group);
    CHECK(count == 2);
    spawner.SetState(SpawnerState::Inactive);
    CHECK(live->IsDespawned());
    spawner.SetState(SpawnerState::Once);
    spawner.Update(0,group);
    CHECK(count == 3);
    live->Despawn();
    spawner.Update(100,group);
    CHECK(count == 3);
    spawner.SetState(SpawnerState::Inactive);
    spawner.SetState(SpawnerState::Once);
    spawner.Update(0,group);
    CHECK(count == 4);
}

void DespawnOnDeath()
{
    toy::Application app;
    std::vector<LifecycleState> events;
    auto record = [&](const LifecycleEvent& event)
    {
        events.push_back(event.body.GetLifecycleState());
    };
    Body retained(app);
    retained.OnDeactivated().Connect(record);
    int despawns = 0;
    retained.OnDespawned().Connect([&](const LifecycleEvent&) { ++despawns; });
    retained.BeginDying(false);
    app.GetActorManager()->Update(1.0f, false);
    app.GetActorManager()->Update(30.0f, false);
    CHECK(retained.GetLifecycleState() == LifecycleState::Downed);
    CHECK(retained.visible && !retained.collisionEnabled);
    CHECK(!retained.IsActive() && !retained.CanCollect() && despawns == 0);
    retained.Despawn();
    app.GetActorManager()->Update(1.0f, false);
    CHECK(retained.CanCollect() && !retained.visible && despawns == 1);

    CHECK(events.size() == 1 && events.back() == LifecycleState::Dying);

    Body removed(app);
    removed.OnDeactivated().Connect(record);
    removed.BeginDying(true);
    app.GetActorManager()->Update(1.0f, false);
    app.GetActorManager()->Update(1.0f, false);
    CHECK(removed.IsDespawned() && removed.CanCollect());
    CHECK(events.size() == 2 && events.back() == LifecycleState::Dying);

    Body exiting(app);
    exiting.OnDeactivated().Connect(record);
    exiting.BeginStageExit(.2f);
    exiting.Despawn();
    CHECK(events.size() == 3 && events.back() == LifecycleState::Exiting);

    Body direct(app);
    direct.OnDeactivated().Connect(record);
    direct.Despawn();
    direct.Despawn();
    CHECK(events.size() == 4 && events.back() == LifecycleState::Despawning);
}
} // namespace

void RunCharacterTests()
{
    EventTriggers();
    MeleeApproach();
    CharacterRoleRequirements();
    PlayerValidation();
    CharacterGroundPose();
    CharacterAppearanceAndVision();
    CharacterBodyDefaults();
    CharacterBodyValidation();
    CharacterCombatSettings();
    EditMotionSpeeds();
    CharacterMotionAssignments();
    SharedMotionTable();
    CharacterFootsteps();
    HitStopTiming();
    KnockbackMotion();
    AttackKnockback();
    PhaseSpawnSlots();
    DespawnOnDeath();
}
} // namespace tests
