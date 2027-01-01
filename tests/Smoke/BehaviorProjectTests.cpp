#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitScript/LuaEngine.h"
#include "KitCharacter/Behavior/BehaviorJson.h"
#include "../../Game/ProjectData.h"
#include "KitEvent/EventDocument.h"
#include "DesignerFixture.h"
#include "TestSupport.h"
#include "Utils/JsonHelper.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "CharacterDesigner/Project.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/LuaAssist.h"
#include <chrono>
#include <fstream>
using namespace character_designer;
namespace fs = std::filesystem;

// プロジェクトから読み込む振る舞い定義を、正常な登録と不正な参照の両面から検証する。
int main()
{
    {
        auto usage = ScanActions(R"lua(-- ctx:request("Ignored")
local note = [[ctx:request('Text')]]
--[[
-- @action Comment
]]
ctx : request ( -- a
    'ToyKit.Idle')
ctx:request("ToyKit.Idle")
ctx:request("ToyKit.Move", input)
ctx:request(name)
ctx:request("ToyKit." .. suffix)
-- @action ToyKit.Jump
)lua");
        CHECK(usage.ids == std::vector<std::string>({"ToyKit.Idle", "ToyKit.Move", "ToyKit.Jump"}));
        auto scoped = ScanActions(R"lua(
other:request("Other")
myctx:request("Prefix")
obj . ctx:request("Field")
other:request(dynamic)
ctx -- receiver
 : request("Hero.Idle")
)lua");
        CHECK(scoped.ids == std::vector<std::string>{"Hero.Idle"});
        CHECK(scoped.literals.size() == 1 && scoped.dynamicLines.empty());
        CHECK(usage.annotated && usage.dynamicLines == std::vector<int>({10, 11}));
        CHECK(usage.literals.size() == 3 && usage.literals.front().line == 7);
        CHECK(ScanActions("ctx:request('Unfinished").ids.empty());
        CHECK(ScanActions("ctx:request('Removed' .. name)").ids.empty());
    }
    {
        rt::BehaviorDeclaration declaration;
        declaration.id = "Hero.Idle";
        declaration.spec.requiredActions = {"ToyKit.Idle"};
        declaration.spec.defaults["speed"] = 2.f;
        declaration.spec.fields["speed"] = {"Speed", "m/s", 0.f, 10.f, .1f};
        declaration.spec.description = "Idle";
        declaration.spec.signalSlots["arrived"] = "到着";
        const auto signals = ScanActions("ctx:emitSignalSlot('arrived')");
        CHECK(signals.signalSlots == std::vector<std::string>{"arrived"} && signals.ids.empty());
        signals.ValidateSlots(declaration.spec, declaration.id);
        declaration.spec.parameterSchema = "Movement";
        const auto source = rt::BehaviorDeclarationJson(declaration);
        const auto updated = rt::UpdateBehaviorActions(
            source, declaration.id, declaration.spec.requiredActions, {"ToyKit.Move"});
        auto parsed = rt::ParseBehaviorDeclaration(updated);
        CHECK(parsed.spec.signalSlots == declaration.spec.signalSlots);
        CHECK(parsed.spec.requiredActions == std::vector<std::string>{"ToyKit.Move"});
        CHECK(parsed.spec.defaults == declaration.spec.defaults);
        CHECK(parsed.spec.fields.at("speed").unit == "m/s");
        CHECK(parsed.spec.description == "Idle" && parsed.spec.parameterSchema == "Movement");
        try
        {
            rt::UpdateBehaviorActions(updated, declaration.id, declaration.spec.requiredActions, {});
            CHECK(false);
        }
        catch (const std::runtime_error&) {}
        CHECK(rt::ParseBehaviorDeclaration(R"({"version":1,"id":"Hero.Shared"})").inherits);
    }
    BehaviorIndex oni;
    {
        const Project source{"Game/OniTaiji"};
        oni.Refresh(source.Paths(), source.CurrentEvents());
    }
    CHECK(oni.issues.empty());
    std::set<std::string> owned;
    for (const auto& [graph, users] : oni.users)
    {
        CHECK(users.size() == 1);
    }
    for (const auto* id : {"Master", "Grandfather", "Grandmother", "Noriko", "Bunny", "Dino", "Orc", "Ninja", "Momotaro", "Cactoro"})
    {
        const auto& data = oni.characters.at(id);
        CHECK(data.stateGraph == id);
        auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), data).registry;
        for (const auto& row : oni.definitions.at(data.stateGraph).states)
        {
            const bool playerDialogue = std::string_view(id) == "Momotaro" && row.id == "Dialogue";
            if (playerDialogue)
            {
                CHECK(row.behavior == "ToyKit.Idle");
            }
            const bool native = playerDialogue || row.behavior == "ToyKit.Inactive" || row.behavior == "ToyKit.ExitStage";
            CHECK(row.implementation == (native ? "C++" : "Lua"));
            const auto& spec = registry.behaviors.at(row.behavior);
            if (spec.preset)
            {
                continue;
            }
            CHECK(spec.script == data.id + "_" + row.id + ".lua");
            CHECK(owned.insert(spec.script).second);
            const auto source = ReadScript(game_entry::ProjectData("Game/OniTaiji"), spec.script);
            CHECK(source.find("require(") == std::string::npos);
            const auto usage = ScanActions(source);
            CHECK(usage.dynamicLines.empty());
            CHECK(std::ranges::is_permutation(usage.ids, spec.requiredActions));
        }
    }
    CHECK(owned.size() == 2);
    for (const std::string id : {"Grandfather", "Grandmother", "Master", "Noriko", "Bunny", "Cactoro", "GroveSpirit"})
    {
        const auto& actor = oni.characters.at(id);
        const auto& graph = oni.definitions.at(actor.stateGraph);
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), actor);
        ValidateCharacterGraph(resolver.registry, actor, graph);
        const bool returning = id == "Cactoro" || id == "GroveSpirit";
        const auto& row = graph.states.at(returning ? 2 : 0);
        CHECK(row.implementation == "Lua" && row.id == (returning ? "Return" : "Roam"));
        const auto& spec = resolver.registry.behaviors.at(row.behavior);
        const auto actions = spec.ResolveActions(row.actionBindings).ids;
        if (returning)
        {
            CHECK(actions == std::vector<std::string>{"ToyKit.ReturnHome"});
            CHECK(row.behavior == "ToyKit.Preset.ReturnHome");
            CHECK(row.signalBindings.at("arrived") == "Cactoro.Arrived");
            auto invalid = graph;
            invalid.states[2].signalBindings["unknown"] = "Cactoro.Arrived";
            try
            {
                ValidateCharacterGraph(resolver.registry, actor, invalid);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
            toy::kit::EventRegistry events;
            events.Register({"Test.Scene", {}, toy::kit::EventScope::Scene});
            events.Register({"Test.Payload", {}, toy::kit::EventScope::Self, {{"value", toy::kit::EventFieldType::Number}}});
            for (const auto* name : {"Test.Scene", "Test.Payload"})
            {
                auto probe = graph;
                probe.transitions.clear();
                probe.states[2].signalBindings["arrived"] = name;
                try
                {
                    toy::kit::ValidateEventReferences(events, probe);
                    CHECK(false);
                }
                catch (const std::invalid_argument&)
                {
                }
            }
            CHECK(resolver.registry.ResolveParameters(row).at("arrivalDistance") == .1f);
            CHECK(rt::ParseDefinition(rt::DefinitionJson(graph), graph.id).states == graph.states);
            CHECK(graph.transitions.back().name == "Cactoro.Arrived");
        }
        else if (id == "Bunny")
        {
            CHECK(resolver.registry.ResolveParameters(row).at("safeDistance") == 15.f);
            CHECK(actions.size() == 6 && row.parameters.at("stopRange") == 4.f);
        }
        else if (id == "Noriko")
        {
            CHECK(row.parameters.at("moveSpeed") == 4.f && row.parameters.at("stopRange") == 0.f);
        }
        else
        {
            const std::vector<std::string> expected{"ToyKit.Idle", "ToyKit.FaceTarget", "ToyKit.Patrol"};
            CHECK(std::ranges::is_permutation(actions, expected));
        }
    }
    for (const auto* id : {"Master", "Grandfather", "Grandmother", "Noriko"})
    {
        const auto& dialogue = oni.definitions.at(id).states.at(1);
        CHECK(dialogue.behavior == "ToyKit.Preset.Dialogue");
        CHECK(dialogue.parameters.at("playTalkMotion") == (std::string_view(id) == "Noriko" ? 0 : 1));
    }
    for (const auto* id : {"Orc", "Ninja", "Dino", "Bunny", "Cactoro", "GroveSpirit", "FrostOni",
                           "ShadowOni", "ShadowBeast", "SnowApe", "PassOni", "MasterBoss", "Calamity", "MagakageClone"})
    {
        const auto& states = oni.definitions.at(id).states;
        CHECK(std::ranges::any_of(states, [](const auto& row)
        {
            return row.behavior == "ToyKit.Preset.AdaptiveMelee" && row.parameterSchema == "ToyKit.Battle";
        }));
    }
    const auto& cactus = oni.definitions.at("Cactoro");
    CHECK(cactus.transitions.back().IsEvent() && cactus.transitions.back().name == "Cactoro.Arrived");
    for (const auto* id : {"Dino", "Orc", "Bunny"})
    {
        const auto& states = oni.definitions.at(id).states;
        CHECK(states.at(2).behavior == "ToyKit.Preset.ReturnHome");
        if (std::string_view(id) == "Bunny")
        {
            continue;
        }
        CHECK(states.front().behavior == "ToyKit.Preset.Idle");
    }
    for (const std::string id : {"Inumaru", "InumaruCompanion", "Hisui", "HisuiCompanion"})
    {
        const auto& actor = oni.characters.at(id);
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), actor);
        const auto& registry = resolver.registry;
        auto graph = oni.definitions.at(id);
        auto& battle = graph.states.at(1);
        const bool dog = id.starts_with("Inumaru");
        CHECK(battle.behavior == (dog ? "ToyKit.Preset.RushAndMelee" : "ToyKit.Preset.RangedAndMelee"));
        const auto args = registry.ResolveParameters(battle);
        CHECK(args.at(dog ? "combo" : "keepRange") == (dog != id.ends_with("Companion") ? 1 : 0));
        if (id == "HisuiCompanion")
        {
            auto& follow = graph.states.front();
            CHECK(follow.behavior == "ToyKit.Preset.AerialFollow" && follow.parameterSchema == follow.behavior);
            CHECK(registry.CompanionDistances(graph).maxLeaderDistance == 10);
            CHECK(registry.ResolveParameters(follow).at("followSpeed") == 14);
            CHECK(registry.behaviors.at(follow.behavior).ParameterIssue({{"stopDistance", 5}}));
            follow.implementation = "C++";
        }
        battle.implementation = "C++";
        ValidateCharacterGraph(registry, actor, graph);
        CHECK(ResolveBehavior(resolver, battle, id)->PrepareEnter().empty());
        const auto& spec = registry.behaviors.at(battle.behavior);
        CHECK(spec.ParameterIssue({{dog ? "combo" : "keepRange", .5f}}));
        if (!dog)
        {
            CHECK(args.at("closeResponse") == 0 && args.at("repositionChance") == 0);
            CHECK(spec.ParameterIssue({{"closeResponse", 1.5f}}));
            CHECK(spec.ParameterIssue({{"repositionMode", 3}}));
            battle.actionBindings = {{"attack", ""}, {"dodge", "ToyKit.Dodge"}};
            battle.parameters["closeResponse"] = 3;
            battle.parameters["dodgeChance"] = 1;
            const auto saved = rt::ParseDefinition(rt::DefinitionJson(graph), graph.id);
            ValidateCharacterGraph(registry, actor, saved);
            CHECK(saved.states.at(1).actionBindings == battle.actionBindings);
            CHECK(saved.states.at(1).parameters == battle.parameters);
            CHECK(spec.ParameterIssue({{"shotNear", 12}, {"shotFar", 10}}));
        }
    }
    for (const std::string id : {"Noriko", "Rasetsumaru"})
    {
        const auto& actor = oni.characters.at(id);
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), actor);
        const auto& graph = oni.definitions.at(actor.stateGraph);
        auto saved = rt::ParseDefinition(rt::DefinitionJson(graph), graph.id);
        const bool npc = id == "Noriko";
        auto& row = saved.states.at(npc ? 0 : 1);
        CHECK(row.behavior == (npc ? "ToyKit.Preset.ThreatenAndFlee" : "ToyKit.Preset.PhasedMelee"));
        CHECK(row.actionBindings.at(npc ? "threaten" : "phaseChange") == (npc ? "OniTaiji.Threaten" : "OniTaiji.Roar"));
        CHECK(row.parameters == graph.states.at(npc ? 0 : 1).parameters);
        CHECK(row.actionBindings == graph.states.at(npc ? 0 : 1).actionBindings);
        for (const auto* language : {"Lua", "C++"})
        {
            row.implementation = language;
            ValidateCharacterGraph(resolver.registry, actor, saved);
            CHECK(ResolveBehavior(resolver, row, id)->PrepareEnter().empty());
        }
    }
    // 移行した Battle は両言語で同じ割り当てを解決し、保存後もパラメーターを維持する。
    for (const std::string id : {"Sarukichi", "SarukichiCompanion", "MagakageBoss", "CalamityAwakened"})
    {
        const auto& actor = oni.characters.at(id);
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), actor);
        const auto& graph = oni.definitions.at(actor.stateGraph);
        auto saved = rt::ParseDefinition(rt::DefinitionJson(graph), graph.id);
        auto& battle = *std::ranges::find_if(saved.states, [](const auto& row) { return row.id == "Battle"; });
        const auto& original = *std::ranges::find_if(graph.states, [](const auto& row) { return row.id == "Battle"; });
        CHECK(battle.actionBindings == original.actionBindings && battle.parameters == original.parameters);
        const bool caster = id == "MagakageBoss" || id == "CalamityAwakened";
        CHECK(battle.behavior == (caster ? "ToyKit.Preset.Caster" :
            id == "Sarukichi" ? "ToyKit.Preset.MultiMelee" : "ToyKit.Preset.StrafeAndAttack"));
        for (const auto* language : {"Lua", "C++"})
        {
            battle.implementation = language;
            ValidateCharacterGraph(resolver.registry, actor, saved);
            CHECK(ResolveBehavior(resolver, battle, actor.id)->PrepareEnter().empty());
        }
        if (caster)
        {
            CHECK(battle.actionBindings.at("cast1") ==
                (id == "MagakageBoss" ? "OniTaiji.BlackFireball" : "OniTaiji.WingVolley"));
            battle.actionBindings.erase("cast1");
            try
            {
                ValidateCharacterGraph(resolver.registry, actor, saved);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
        }
    }
    // 実際に複数の Melee を持つ猿吉で、State 別の割り当てと保存を確認する。
    {
        const auto& actor = oni.characters.at("Sarukichi");
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), actor);
        const auto& flee = resolver.registry.behaviors.at("ToyKit.Preset.ThreatenAndFlee");
        CHECK(!flee.ParameterIssue({}));
        CHECK(flee.ParameterIssue({{"rearmRange", 2.3f}}).has_value());
        CHECK(flee.ParameterIssue({{"waitMin", 11}}).has_value());
        CHECK(flee.ParameterIssue({{"selectionMode", .5f}}).has_value());
        const auto& phased = resolver.registry.behaviors.at("ToyKit.Preset.PhasedMelee");
        CHECK(!phased.ParameterIssue({{"specialInterval", 2}}));
        CHECK(phased.ParameterIssue({{"specialInterval", 1.5f}}).has_value());
        const auto& caster = resolver.registry.behaviors.at("ToyKit.Preset.Caster");
        CHECK(!caster.ParameterIssue({{"castPattern", 2}}));
        CHECK(caster.ParameterIssue({{"castPattern", 1.5f}}).has_value());
        CHECK(caster.ParameterIssue({{"castPattern", 3}}).has_value());
        const auto& registry = resolver.registry;
        rt::StateGraph graph{actor.stateGraph, "A", {
            {"A", "ToyKit.Preset.StrafeAndAttack", {}, {}, "Lua"},
            {"B", "ToyKit.Preset.StrafeAndAttack", {}, {}, "C++"}}, {}};
        graph.states[0].actionBindings["attack"] = "OniTaiji.SpinSweep";
        graph.states[1].actionBindings["attack"] = "OniTaiji.TripleThrust";
        const auto saved = rt::ParseDefinition(rt::DefinitionJson(graph), graph.id);
        ValidateCharacterGraph(registry, actor, saved);
        const auto users = registry.CollectActionUsers(saved);
        CHECK(users.at("OniTaiji.SpinSweep") == std::vector<std::string>{"A"});
        CHECK(users.at("OniTaiji.TripleThrust") == std::vector<std::string>{"B"});
        CHECK(!users.contains("ToyKit.Melee"));
    }
    const auto& ninja = oni.characters.at("Ninja");
    auto kitResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), ninja);
    auto& kit = kitResolver.registry;

    for (const auto& [id, spec] : kit.behaviors)
    {
        if (!id.starts_with("ToyKit.Preset.") || spec.script.empty())
        {
            continue;
        }
        const auto usage = ScanActions(*kitResolver.ResolveScript(spec).source);
        CHECK(usage.ids.empty() && usage.dynamicSlotLines.empty());
        CHECK(usage.slots.size() == spec.actionSlots.size());
        for (const auto& slot : usage.slots)
        {
            CHECK(spec.actionSlots.contains(slot));
        }
    }

    // 実装言語と無関係に、標準設定で装備する技の集合を固定する。
    const std::map<std::string, std::vector<std::string>> defaultsByBehavior{
        {"ToyKit.Preset.GuardAndCounter", {"ToyKit.Chase", "ToyKit.Observe", "ToyKit.Melee", "ToyKit.Retreat", "ToyKit.Guard"}},
        {"ToyKit.Preset.DodgeAndCounter", {"ToyKit.Chase", "ToyKit.Observe", "ToyKit.Melee", "ToyKit.Strafe", "ToyKit.Dodge"}},
        {"ToyKit.Preset.AdaptiveMelee", {"ToyKit.Chase", "ToyKit.Melee", "ToyKit.Observe", "ToyKit.Retreat", "ToyKit.Strafe"}},
        {"ToyKit.Preset.AerialFollow", {"ToyKit.FollowLeader", "ToyKit.Idle", "ToyKit.Land", "ToyKit.PlayMotion", "ToyKit.TakeOff"}},
        {"ToyKit.Preset.Dialogue", {"ToyKit.FaceTarget", "ToyKit.Idle", "ToyKit.PlayMotion"}},
        {"ToyKit.Preset.FollowLeader", {"ToyKit.FollowLeader", "ToyKit.Idle"}},
        {"ToyKit.Preset.Idle", {"ToyKit.Idle"}},
        {"ToyKit.Preset.RangedAndMelee", {"ToyKit.AdjustDistance", "ToyKit.Aim", "ToyKit.BeginAim", "ToyKit.Chase", "ToyKit.EndAim", "ToyKit.Melee", "ToyKit.Observe", "ToyKit.ProjectileAttack", "ToyKit.Retreat", "ToyKit.SeekShotPath", "ToyKit.Strafe", "ToyKit.WaitForShot"}},
        {"ToyKit.Preset.ReturnHome", {"ToyKit.ReturnHome"}},
        {"ToyKit.Preset.RushAndMelee", {"ToyKit.Chase", "ToyKit.Melee", "ToyKit.Observe", "ToyKit.Rush", "ToyKit.Strafe"}},
        {"ToyKit.Preset.Wander", {"ToyKit.Idle", "ToyKit.WalkToOffset"}},
    };
    for (const auto& [id, expected] : defaultsByBehavior)
    {
        rt::StateGraph graph{"Test", "Trial", {{"Trial", id, {}, {}}}, {}};
        const auto users = kit.CollectActionUsers(graph);
        CHECK(users.size() == expected.size());
        for (const auto& action : expected)
        {
            CHECK(users.contains(action));
        }
    }

    {
        const auto follow = kitResolver.ResolveScript(kit.behaviors.at("ToyKit.Preset.FollowLeader"));
        const auto utilities = follow.modules->sources.at("ToyKit.Utilities.Distance").source;
        const auto other = kitResolver.ResolveScript(kit.behaviors.at("ToyKit.Preset.AdaptiveMelee"));
        CHECK(other.modules->sources.at("ToyKit.Utilities.Distance").source == utilities);
    }
    {
        const auto& master = oni.characters.at("Master");
        const auto npcResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), master);
        auto& npc = npcResolver.registry;
        for (const auto& [id, spec] : npc.behaviors)
        {
            if (!id.starts_with("ToyKit.Preset.")) continue;
            CHECK(spec.preset && spec.create && !spec.script.empty());
            toy::kit::character::StateDefinition row{"Trial", id, {}, {}, "Lua"};
            const auto defaults = npc.ResolveParameters(row);
            CHECK(ResolveBehavior(npcResolver, row, master.id)->PrepareEnter().empty());
            row.implementation = "C++";
            CHECK(npc.ResolveParameters(row) == defaults);
            CHECK(ResolveBehavior(npcResolver, row, master.id)->PrepareEnter().empty());
        }
        CHECK(ActionArguments(npc.actions.at("ToyKit.RunToTarget")) == ", {speed=8, stopDistance=2}");
        CHECK(ActionArguments(npc.actions.at("ToyKit.AdjustDistance")) == ", {speed=2, stopDistance=2}");
        CHECK(npc.behaviors.at("ToyKit.Preset.Follow").ParameterIssue({{"resumeDistance", 10}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Chase").ParameterIssue({{"loseDistance", 4}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Guard").ParameterIssue({{"guardRadius", 2}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.DodgeAndCounter").ParameterIssue({{"dodgeDirection", 2.5f}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.GuardAndCounter").ParameterIssue({{"reactionChance", 1.1f}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.TimedFlee").ParameterIssue({{"fleeDurationMin", 3}}));
        for (const auto* name : {"Dialogue", "Chase", "Guard", "TimedFlee", "Follow", "WatchTarget", "Flee", "Shy", "Curious", "KeepDistance",
                                 "Timid", "Friendly", "Lazy", "Territorial", "Playful"})
        {
            const auto id = std::string("ToyKit.Preset.") + name;
            const auto& spec = npc.behaviors.at(id);
            CHECK(spec.preset && spec.parameterSchema == id && !spec.ParameterIssue({}));
            std::ifstream file(rt::ResolveScriptPath(npcResolver.paths, spec));
            const std::string source{std::istreambuf_iterator<char>(file), {}};
            CHECK(std::ranges::is_permutation(ScanActions(source).ids, spec.requiredActions));
            rt::StateGraph graph{master.stateGraph, "Trial", {{"Trial", id, {}, {}, "Lua"}}, {}};
            ValidateCharacterGraph(npc, master, graph);
            CHECK(ResolveBehavior(npcResolver, graph.states.front(), master.id)->Diagnostic().empty());
        }
        CHECK(npc.behaviors.at("ToyKit.Preset.Timid").ParameterIssue({{"safeDistance", 6}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Friendly").ParameterIssue({{"greetDistance", 8}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Territorial").ParameterIssue({{"guardRadius", 2}}));
        const auto& orc = oni.characters.at("Orc");
        const auto enemyResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), orc);
        auto& enemy = enemyResolver.registry;
        for (const auto* name : {"AdaptiveMelee", "AggressiveMelee", "DefensiveMelee", "HitAndRun",
                                 "MultiMelee", "StrafeAndAttack", "Coward", "Berserker", "GuardAndCounter", "DodgeAndCounter"})
        {
            const auto id = std::string("ToyKit.Preset.") + name;
            const auto& spec = enemy.behaviors.at(id);
            CHECK(spec.library.category == "Combat" && !spec.ParameterIssue({}));
            std::ifstream file(rt::ResolveScriptPath(enemyResolver.paths, spec));
            const std::string source{std::istreambuf_iterator<char>(file), {}};
            CHECK(std::ranges::is_permutation(ScanActions(source).ids, spec.requiredActions));
            auto graph = oni.definitions.at("Orc");
            auto& battle = graph.states.at(1);
            CHECK(battle.id == "Battle" && battle.parameterSchema == "ToyKit.Battle");
            battle.behavior = id;
            ValidateCharacterGraph(enemy, orc, graph);
            CHECK(ResolveBehavior(enemyResolver, battle, orc.id)->PrepareEnter().empty());
            rt::StateGraph standalone{ninja.stateGraph, "Trial", {{"Trial", id, {}, {}, "Lua"}}, {}};
            ValidateCharacterGraph(kit, ninja, standalone);
        }
        CHECK(npc.behaviors.at("ToyKit.Preset.Flee").ParameterIssue({{"safeDistance", 4}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Shy").ParameterIssue({{"followDistance", 2}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.Curious").ParameterIssue({{"stopDistance", 11}}));
        CHECK(npc.behaviors.at("ToyKit.Preset.KeepDistance").ParameterIssue({{"minDistance", 7}}));
    }
    auto idle = oni.definitions.at(ninja.stateGraph);
    auto& first = idle.states.front();
    CHECK(first.behavior == "ToyKit.Preset.FollowLeader");
    const auto configured = kit.ResolveParameters(first);
    CHECK(toy::kit::character::CharacterJson(ninja).find("followDistance") == std::string::npos);
    CHECK(toy::kit::character::CharacterJson(ninja).find("\"companion\"") == std::string::npos);
    first.parameters = {{"followDistance", 2}, {"stopDistance", 1}, {"returnDistance", 3}};
    ValidateCharacterGraph(kit, toy::kit::character::ParseCharacter(toy::kit::character::CharacterJson(ninja)), idle);
    CHECK(first.parameterSchema == "ToyKit.Preset.FollowLeader");
    first.behavior = "ToyKit.Idle";
    first.implementation = "C++";
    ValidateCharacterGraph(kit, ninja, idle);
    CHECK(kit.ResolveParameters(first).at("returnDistance") == 3);
    CHECK(kit.ResolveParameters(first).at("delay") == 3);
    CHECK(kit.CompanionDistances(idle).returnDistance == 3);
    first.parameterSchema.clear();
    first.parameters.clear();
    first.implementation = "Lua";
    first.behavior = "ToyKit.Preset.Idle";
    CHECK(kit.behaviors.at(first.behavior).preset);
    ValidateCharacterGraph(kit, ninja, idle);
    CHECK(ResolveBehavior(kitResolver, first, "Ninja")->PrepareEnter().empty());
    first.behavior = "ToyKit.Preset.FollowLeader";
    auto invalid = [&](const auto& data) {
        try
        {
            ValidateCharacterGraph(kit, data, idle);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    };
    first.parameters = {{"followDistance", 3}, {"stopDistance", 1}};
    ValidateCharacterGraph(kit, ninja, idle);
    first.parameters["followDistance"] = 5;
    invalid(ninja);
    first.parameters["followDistance"] = 1;
    invalid(ninja);
    first.parameters = {{"stopDistance", -1}};
    invalid(ninja);
    first.behavior = "ToyKit.Preset.Wander";
    auto walker = ninja;
    first.parameters = {{"waitMin", 3}};
    invalid(walker);
    first.parameters = {{"radius", 101}};
    invalid(walker);
    first.parameters = {{"radius", 6}};
    ValidateCharacterGraph(kit, walker, idle);
    auto dir = fs::temp_directory_path() / ("ToyBehavior-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{dir};
    CreateDesignerFixture(dir / "StarRelay");
    const Project project{dir / "StarRelay"};
    BehaviorIndex index;
    index.Refresh(project.Paths(), project.CurrentEvents());
    CHECK(index.issues.empty() && index.users.at("TestGreeting").size() == 1);
    // Freeze state ordering, implementations, parameters and transition priority before the UI migration.
    for (const auto* game : {&oni, &index})
    {
        for (const auto& [id, graph] : game->definitions)
        {
            auto file = dir / (id + ".json");
            std::ofstream(file) << rt::DefinitionJson(graph);
            CHECK(rt::DefinitionJson(rt::ReadDefinition(file)) == rt::DefinitionJson(graph));
        }
    }
    const auto& ninjaGraph = oni.definitions.at(ninja.stateGraph);
    {
        auto graph = ninjaGraph;
        graph.agent.targeting.policy = toy::kit::TargetPolicy::LowestHp;
        graph.agent.targeting.switchCooldownSec = 2.25f;
        graph.agent.detectionDistance = 11;
        auto& battle = graph.states.at(1);
        CHECK(battle.parameterSchema == "ToyKit.Battle");
        battle.parameters["attackRange"] = 3;
        battle.parameters["disengageDistance"] = 23;
        battle.behavior = "ToyKit.Idle";
        battle.implementation = "C++";
        ValidateCharacterGraph(kit, ninja, graph);
        const auto file = dir / (graph.id + ".json");
        std::ofstream(file) << rt::DefinitionJson(graph);
        const auto saved = rt::ReadDefinition(file);
        CHECK(saved.agent.targeting.policy == toy::kit::TargetPolicy::LowestHp);
        CHECK(saved.agent.detectionDistance == 11 && saved.agent.targeting.switchCooldownSec == 2.25f);
        CHECK(kit.ResolveParameters(saved.states.at(1)).at("disengageDistance") == 23);
        CHECK(kit.ResolveParameters(saved.states.at(1)).at("attackRange") == 3);
        graph.agent.detectionDistance = -1;
        try
        {
            ValidateCharacterGraph(kit, ninja, graph);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
        graph = saved;
        graph.states.at(1).parameters["retreatChance"] = 2;
        try
        {
            ValidateCharacterGraph(kit, ninja, graph);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    {
        const auto& bunny = oni.characters.at("Bunny");
        auto graph = oni.definitions.at(bunny.stateGraph);
        auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), bunny).registry;
        auto& roam = graph.states.front();
        CHECK(roam.parameterSchema == "ToyKit.Flee");
        roam.parameters["radius"] = 5;
        ValidateCharacterGraph(registry, bunny, graph);
        const auto args = registry.ResolveParameters(roam);
        CHECK(args.at("radius") == 5 && args.contains("moveSpeed"));
        roam.parameters["fleeDurationMin"] = 8;
        roam.parameters["fleeDurationMax"] = 1;
        try
        {
            ValidateCharacterGraph(registry, bunny, graph);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    auto distances = kit.CompanionDistances(ninjaGraph);
    CHECK(distances.stopDistance == configured.at("stopDistance") && distances.followDistance == configured.at("followDistance"));
    CHECK(distances.returnDistance == configured.at("returnDistance") && distances.maxLeaderDistance == configured.at("maxLeaderDistance"));
    const auto& follow = kit.behaviors.at("ToyKit.Preset.FollowLeader");
    const auto values = follow.Resolve({{"followDistance", 10.9f}, {"stopDistance", 8.9f}});
    CHECK(values.at("returnDistance") == 4 && values.at("maxLeaderDistance") == 20);
    const auto issue = follow.ParameterIssue(values);
    CHECK(issue && issue->key == "returnDistance" && issue->message.find("10.9") != std::string::npos);
    CHECK(!follow.ParameterIssue({{"returnDistance", 10.9f}, {"followDistance", 10.9f}}));
    CHECK(follow.ParameterIssue({{"stopDistance", 4}})->key == "stopDistance");
    CHECK(follow.ParameterIssue({{"returnDistance", 20}})->key == "maxLeaderDistance");
    const auto& rules = oni.definitions.at(ninja.stateGraph).transitions;
    CHECK(rules.size() == 4 && rules.front().operation == rt::Operation::Reset);
    CHECK(rules[1].name == "ToyKit.Attacked" && rules[2].name == "ToyKit.TargetSeen");
    auto guide = index.characters.at("Guide");
    auto d = index.definitions.at("TestGreeting");
    const auto blank = *LoadLuaTemplate(Project{"Game/OniTaiji"}, 0).draftSource;
    BehaviorDraft probeDraft;
    const auto probeId = probeDraft.Add(project.Paths(), "Probe", {}, blank);
    const auto linkedResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), guide);
    auto& linked = linkedResolver.registry;
    CHECK(linked.catalogStatus.empty());
    {
        // A Designer-authored pair exercises manifest caching independently of the linked module.
        const auto scripts = project.game / "KitGear/Scripts/Behaviors";
        const auto manifest = scripts / "CacheProbe.json";
        std::ofstream(manifest) << R"({"version":1,"id":"StarRelay.CacheProbe","requiredActions":[]})";
        const std::string behavior = R"lua(
            local helper = require("CacheHelper")
            assert(helper.value == 1 and helper == require("CacheHelper"))
            helper.value = 2
            return {}
        )lua";
        std::ofstream(scripts / "CacheProbe.lua") << behavior;
        std::ofstream(scripts / "CacheHelper.lua") << "return require('CacheNested')";
        std::ofstream(scripts / "CacheNested.lua") << "return {value=1}";
        auto cache = std::make_shared<rt::CharacterDefinitions>();
        // 別のキャラクターと解決経路でも同じファイルを一度だけ読み込む。
        const auto lua = scripts / "CacheProbe.lua";
        const std::string id = "StarRelay.CacheProbe";
        auto graph = d;
        graph.states.back().behavior = id;
        auto runtime = rt::CharacterResolver::ForRuntime(project.Paths(), guide, cache);
        auto firstTemplate = rt::ResolveCharacterTemplate(runtime, guide, &graph);
        const auto originalSource = firstTemplate.scripts.at(id).source;
        CHECK(*originalSource == behavior);
        const auto modules = firstTemplate.scripts.at(id).modules;
        CHECK(modules->sources.at("CacheProbe").source == originalSource);
        CHECK(fs::remove(scripts / "CacheHelper.lua"));
        CHECK(fs::remove(scripts / "CacheNested.lua"));
        fs::remove(lua);
        auto another = guide;
        another.id = "OtherGuide";
        auto designer = rt::CharacterResolver::ForProject(project.Paths(), another, cache);
        const auto secondTemplate = rt::ResolveCharacterTemplate(designer, another, &graph);
        CHECK(secondTemplate.scripts.at(id).source == originalSource);
        CHECK(secondTemplate.scripts.at(id).modules == modules);
        const auto& row = graph.states.back();
        CHECK(rt::ResolveBehavior(designer, row, another.id)->PrepareEnter().empty());
        CHECK(rt::ResolveScripts(runtime, graph, guide.id).contains(row.id));
        auto& spec = designer.registry.behaviors.at(id);
        spec.draftSource = "return {draft=true}";
        CHECK(*designer.ResolveScript(spec).source == *spec.draftSource);
        spec.draftSource.reset();
        CHECK(designer.ResolveScript(spec).source == originalSource);
        cache->Clear();
        auto missing = [&] {
            try { designer.ResolveScript(spec); }
            catch (const std::exception&) { return true; }
            return false;
        };
        CHECK(missing());
        std::ofstream(lua) << "return {updated=true}";
        CHECK(missing());
        cache->Clear();
        const auto updated = designer.ResolveScript(spec);
        CHECK(*updated.source == "return {updated=true}");
        CHECK(!updated.modules->sources.contains("CacheHelper"));
        CHECK(*originalSource == behavior);
        auto one = firstTemplate.Instantiate();
        auto two = secondTemplate.Instantiate();
        CHECK(one.behaviors.at(row.id).instance != two.behaviors.at(row.id).instance);
        auto create = [&](const auto& data) {
            return rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), data, cache).registry;
        };
        auto first = create(guide);
        first.services["Patrol"] = [](auto&, const auto&) { return true; };
        first.behaviors.at("StarRelay.Patrol").defaults.at("delay") = 99;
        auto second = create(index.characters.at("Toby"));
        CHECK(!first.actions.contains("ToyKit.Move") && second.actions.contains("ToyKit.Move"));
        CHECK(!second.services.contains("Patrol"));
        CHECK(second.behaviors.at("StarRelay.Patrol").defaults.at("delay") == 4);
        CHECK(second.behaviors.at("StarRelay.Courier").create);
        CHECK(!second.behaviors.at("StarRelay.Courier").script.empty());
        auto other = rt::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), ninja, cache).registry;
        CHECK(!other.behaviors.contains("StarRelay.Patrol"));
        CHECK(other.behaviors.contains("ToyKit.Preset.WanderAndFlee"));

        const auto file = project.game / "KitGear/StateGraphs/TestGreeting.json";
        const auto api = project.game / "KitGear/Generated/CharacterAPI.json";
        CHECK(cache->Graph(file).initial == "Waiting");
        for (const auto& path : {file, manifest, api})
        {
            fs::rename(path, path.string() + ".saved");
        }
        CHECK(cache->Graph(file).initial == "Waiting");
        CHECK(create(guide).behaviors.contains("StarRelay.CacheProbe"));
        CHECK(!rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), guide).registry.behaviors.contains("StarRelay.CacheProbe"));
        cache->Clear();
        CHECK(!create(guide).behaviors.contains("StarRelay.CacheProbe"));
        bool failed = false;
        try
        {
            cache->Graph(file);
        }
        catch (const std::runtime_error&)
        {
            failed = true;
        }
        CHECK(failed);
        auto revised = d;
        revised.initial = "Greeting";
        std::ofstream(file) << rt::DefinitionJson(revised);
        CHECK(cache->Graph(file).initial == "Greeting");
        cache->Clear();
        std::ofstream(manifest) << "{}";
        failed = false;
        try
        {
            create(guide);
        }
        catch (const std::exception&)
        {
            failed = true;
        }
        CHECK(failed);
        for (const auto& path : {file, manifest, api})
        {
            fs::remove(path);
            fs::rename(path.string() + ".saved", path);
        }
        CHECK(create(guide).behaviors.contains("StarRelay.CacheProbe"));
        CHECK(cache->Graph(file).initial == "Waiting");
    }
    CHECK(!linked.CollectActionUsers(d).contains("ToyKit.WalkToOffset"));
    auto patrolGuide = guide;
    patrolGuide.stateGraph = "TestPatrol";
    const auto& route = index.definitions.at(patrolGuide.stateGraph);
    ValidateCharacterGraph(linked, patrolGuide, route);
    CHECK(linked.CollectActionUsers(route).at("ToyKit.WalkToOffset") == std::vector<std::string>{"Patrol"});
    const auto player = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), index.characters.at("Toby")).registry;
    for (std::string code : {"ctx:request(\"Toy", "ctx:request('Toy')", "ctx:request(\"Toy\", input)"})
    {
        std::string text = "-- 日本語 ctx:request('Ignored')\n" + code;
        toy::kit::gear::LuaSource source;
        source.Highlight(text);
        auto ids = ActionLiterals(text, source);
        CHECK(ids.size() == 1 && ids.front().line == 2);
        auto lit = ids.front();
        text.replace(lit.begin, lit.end - lit.begin + size_t(lit.closed),
                     CompleteAction(lit, text, player.actions.at("ToyKit.Move")));
        CHECK(text.ends_with("ctx:request('ToyKit.Move', input)") ||
              text.ends_with("ctx:request(\"ToyKit.Move\", input)"));
    }
    auto staged = linkedResolver;
    probeDraft.Apply(staged.registry);
    CHECK(staged.registry.behaviors.at(probeId).requiredActions.empty());
    auto lua = ResolveBehavior(staged, {"Test", probeId, {}, {}, "Lua"}, guide.id);
    CHECK(lua->PrepareEnter().empty());
    auto offline = dir / "Offline";
    fs::create_directories(offline / "KitGear/Generated");
    const auto api = offline / "KitGear/Generated/CharacterAPI.json";
    auto fixture = rt::CharacterRegistry::Catalog("StarRelay");
    rt::ActionSpec service{"Test.Offline", "Offline service", {}};
    service.service = "Test.Pulse";
    fixture.RegisterAction(std::move(service));
    std::ofstream(api) << CharacterAPIJson(fixture, "Offline");
    toy::AssetManager assets;
    game_entry::ProjectData::Mount(assets, offline);
    const auto runtimeOnly = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), guide).registry;
    CHECK(!runtimeOnly.offline && runtimeOnly.catalogStatus.empty());
    CHECK(!runtimeOnly.actions.contains("Test.Offline"));
    auto catalog = rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide).registry;
    CHECK(catalog.offline && !catalog.actions.at("Test.Offline").handler);
    CHECK(catalog.behaviors.at("StarRelay.Welcome").script == "GameBehaviorScripts/Welcome.lua");
    const auto& patrol = catalog.behaviors.at("StarRelay.Patrol");
    CHECK(!patrol.create && patrol.catalogOnly && patrol.script == "GameBehaviorScripts/Patrol.lua");
    CHECK(patrol.defaults.at("distance") == 2 && patrol.requiredActions.at(0) == "ToyKit.WalkToOffset");
    auto probe = d;
    probe.states[1].implementation = "C++";
    CHECK(catalog.UnlinkedDependency(probe).find("Behavior StarRelay.Welcome") != std::string::npos);
    probe.states.resize(1);
    CHECK(catalog.UnlinkedDependency(probe).find("Condition StarRelay.InDeliveryRange") != std::string::npos);
    probe.transitions.clear();
    CHECK(catalog.UnlinkedDependency(probe).empty());
    catalog.behaviors.at(probe.states.front().behavior).requiredActions.push_back("Test.Offline");
    CHECK(catalog.UnlinkedDependency(probe).find("Action Test.Offline") != std::string::npos);
    std::ofstream(api) << CharacterAPIJson(rt::CharacterRegistry::Catalog("StarRelay"), "Other");
    auto foreign = rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide).registry;
    CHECK(!foreign.actions.contains("Test.Offline") && !foreign.catalogStatus.empty());
    std::ofstream(api) << "{";
    CHECK(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), guide).registry.catalogStatus.empty());
    CHECK(!rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide).registry.catalogStatus.empty());
    fs::create_directories(offline / "KitGear/Scripts/Behaviors");
    const auto pairs = offline / "KitGear/Scripts/Behaviors";
    std::ofstream(pairs / "Fake.json") << R"({"version":1,"id":"StarRelay.Test","requiredActions":[]})";
    try
    {
        rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    std::ofstream(pairs / "Fake.lua") << "return {}";
    CHECK(rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide).registry.behaviors.at("StarRelay.Test").script == "Fake.lua");
    // 同じ作品でも、Studio 宣言を含むキャッシュを Kit 単体に持ち込まない。
    auto cache = std::make_shared<rt::CharacterDefinitions>();
    CHECK(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), guide, cache).registry.behaviors.contains("StarRelay.Test"));
    assets.Unmount(toy::Mount::Definitions);
    CHECK(!rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), guide, cache).registry.behaviors.contains("StarRelay.Test"));
    CHECK(game_entry::ProjectData(offline).BehaviorScript("../Fake.lua").empty());
    std::ofstream(pairs / "Fake.json")
        << R"({"version":1,"id":"ToyKit.Preset.Fake","requiredActions":[]})";
    try
    {
        rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), guide);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    {
        auto copy = guide;
        copy.id = "PrivateGuide";
        BehaviorDraft edits;
        auto graph = d;
        auto& row = graph.states.front();
        row.implementation = "Lua";
        row.behavior = edits.Copy(project.Paths(), "PrivateGuide_Waiting", kitResolver, "ToyKit.Preset.Idle");
        const auto source = ReadScript(game_entry::ProjectData(project.game), "GameBehaviorScripts/Welcome.lua");
        const auto modified = source + "\n-- only on the copy";
        edits.Edit("StarRelay.Welcome", linked.behaviors.at("StarRelay.Welcome"), source, modified);
        const auto path = project.game / "KitGear/Scripts/Behaviors/PrivateGuide_Waiting.lua";
        // 保存途中で別の編集が入った宣言は復元時に消さず、衝突したファイルを報告する。
        {
            auto test = edits.scripts.at(row.behavior);
            test.script = "Concurrent.lua";
            rt::BehaviorSave save{copy, graph};
            save.edits.push_back({{"StarRelay.Concurrent", test}, std::nullopt});
            const auto manifest = path.parent_path() / "Concurrent.json";
            const auto script = path.parent_path() / test.script;
            try
            {
                rt::BehaviorProject(game_entry::ProjectData(project.game)).Save(save, [&] {
                    std::ofstream(manifest) << "{}";
                    throw std::runtime_error("Validation failed");
                });
                CHECK(false);
            }
            catch (const std::runtime_error& e)
            {
                CHECK(std::string(e.what()).find("Concurrent.json") != std::string::npos);
            }
            CHECK(fs::exists(manifest) && fs::file_size(manifest) == 2 && !fs::exists(script));
            fs::remove(manifest);
        }
        CHECK(!fs::exists(path));
        // A failure publishing the character must undo both Lua pairs and the new graph.
        try
        {
            edits.Save(project.Paths(), project.CurrentEvents(), copy, graph, d, {}, api, nullptr);
            CHECK(false);
        }
        catch (const std::exception&)
        {
        }
        CHECK(!fs::exists(path) && !fs::exists(project.game / "KitGear/StateGraphs/PrivateGuide.json"));
        CHECK(!fs::exists(project.game / "KitGear/Scripts/Behaviors/PrivateGuide_Greeting.json"));
        CHECK(copy.stateGraph == d.id);
        edits.Save(project.Paths(), project.CurrentEvents(), copy, graph, d, {}, project.Characters());
        index.Refresh(project.Paths(), project.CurrentEvents());
        CHECK(index.issues.empty() && index.characters.at(copy.id).stateGraph == copy.id);
        const auto privateGraph = index.definitions.at(copy.id);
        CHECK(privateGraph.states[1].behavior == "StarRelay.PrivateGuide_Greeting");
        CHECK(ReadScript(game_entry::ProjectData(project.game), "PrivateGuide_Greeting.lua") == modified);
        CHECK(ReadScript(game_entry::ProjectData(project.game), "GameBehaviorScripts/Welcome.lua") == source);
        CHECK(rt::DefinitionJson(index.definitions.at(d.id)) == rt::DefinitionJson(d));
        const auto local = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), copy).registry;
        const auto& id = privateGraph.states.front().behavior;
        CHECK(!local.behaviors.at(id).preset);
        auto text = ReadScript(game_entry::ProjectData(project.game), local.behaviors.at(id).script);
        const auto baseline = privateGraph;
        const auto& old = local.behaviors.at(id);
        BehaviorDraft update;
        const std::string dynamic = "return {onTick=function(self,ctx) ctx:request(self.action) end}";
        update.Edit(id, old, text, dynamic);
        try
        {
            update.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, baseline);
            CHECK(false);
        }
        catch (const std::runtime_error& e)
        {
            CHECK(std::string(e.what()).find("@action") != std::string::npos);
        }
        update.Edit(id, old, dynamic, "-- @action ToyKit.FaceTarget\n" + dynamic);
        CHECK(update.scripts.at(id).requiredActions == std::vector<std::string>{"ToyKit.FaceTarget"});
        const std::string literal = "return {onTick=function(self,ctx) ctx:request('ToyKit.FaceTarget') end}";
        update.Edit(id, old, *update.scripts.at(id).draftSource, literal);
        auto preview = local;
        update.Apply(preview);
        const std::vector<std::string> expected{"ToyKit.FaceTarget"};
        CHECK(preview.behaviors.at(id).requiredActions == expected);
        ValidateCharacterGraph(preview, copy, privateGraph);
        CHECK(preview.CollectActionUsers(privateGraph).at("ToyKit.FaceTarget").size() == 2);
        preview.actions.erase("ToyKit.FaceTarget");
        try
        {
            ValidateCharacterGraph(preview, copy, privateGraph);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
        const auto blocker = project.game / "KitGear/StateGraphs/PrivateGuide.json.tmp";
        std::ofstream(blocker) << "busy";
        try
        {
            update.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, baseline);
            CHECK(false);
        }
        catch (const std::runtime_error&)
        {
        }
        CHECK(ReadScript(game_entry::ProjectData(project.game), old.script) == text);
        CHECK(rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), copy).registry.behaviors.at(id).requiredActions == old.requiredActions);
        fs::remove(blocker);
        BehaviorDraft reverted;
        reverted.Edit(id, old, text, text + "\n-- edit");
        reverted.Edit(id, old, text + "\n-- edit", text);
        CHECK(reverted.scripts.empty() && reverted.originals.empty());
        BehaviorDraft stale;
        stale.Edit(id, old, text, text + "\n-- stale");
        update.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, baseline);
        auto updated = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), copy).registry.behaviors.at(id);
        CHECK(updated.requiredActions == expected && updated.parameterSchema == old.parameterSchema);
        try
        {
            stale.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, baseline);
            CHECK(false);
        }
        catch (const std::runtime_error& e)
        {
            CHECK(std::string(e.what()).find("declaration") != std::string::npos);
        }
        text = ReadScript(game_entry::ProjectData(project.game), updated.script);
        BehaviorDraft clear;
        clear.Edit(id, updated, text, blank);
        clear.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, baseline);
        auto empty = rt::CharacterResolver::ForProject(game_entry::ProjectData(project.game), copy).registry.behaviors.at(id);
        CHECK(empty.requiredActions.empty());
        text = blank;
        BehaviorDraft conflict;
        conflict.Edit(id, empty, text, text + "\n-- local");
        std::ofstream(path, std::ios::app) << "\n-- external";
        try
        {
            conflict.Save(project.Paths(), project.CurrentEvents(), copy, privateGraph, privateGraph);
            CHECK(false);
        }
        catch (const std::runtime_error&)
        {
        }
        CHECK(ReadScript(game_entry::ProjectData(project.game), local.behaviors.at(id).script).ends_with("-- external"));
    }
    {
        fs::create_directories(dir / "Game/OniTaiji/KitGear/Scripts");
        const Project temp{dir / "Game/OniTaiji"};
        fs::create_directories(temp.game / "Assets");
        fs::create_directories(dir / "ToyKit/Assets/Scripts");
        fs::copy("ToyKit/Assets/Scripts", dir / "ToyKit/Assets/Scripts", fs::copy_options::recursive);
        fs::copy("ToyKit/Assets/Behaviors", dir / "ToyKit/Assets/Behaviors", fs::copy_options::recursive);
        fs::copy_file("Game/OniTaiji/KitGear/Events.json", temp.game / "KitGear/Events.json");
        for (const auto* folder : {"KitGear/Characters", "KitGear/StateGraphs", "KitGear/Scripts/Behaviors",
                                   "KitGear/Generated"})
        {
            fs::copy(fs::path("Game/OniTaiji") / folder, temp.game / folder, fs::copy_options::recursive);
        }
        {
            // 未リンクの Designer でも一覧から C++ 原本を開ける。編集するまでファイルは不要。
            const auto path = temp.game / "KitGear/StateGraphs/Momotaro.json";
            // 本編の Gear 定義からテスト専用に C++ 原本と Lua 差し替え用の宣言を作る。
            using Json = nlohmann::json;
            const auto api = temp.game / "KitGear/Generated/CharacterAPI.json";
            const auto character = temp.game / "KitGear/Characters/Momotaro.json";
            const auto field = temp.game / "KitGear/Scripts/Behaviors/Momotaro_Field.json";
            auto metadata = Json::parse(std::ifstream(api));
            auto data = Json::parse(std::ifstream(character));
            data.erase("stateGraph");
            std::ofstream(character) << data;
            auto definition = Json::parse(std::ifstream(path));
            definition["states"][0]["implementation"] = "C++";
            metadata["stateGraphs"]["Momotaro"] = definition;
            metadata["assignments"]["Momotaro"] = "Momotaro";
            auto spec = Json::parse(std::ifstream(field));
            spec.erase("version");
            metadata["behaviors"].push_back(spec);
            std::ofstream(api) << metadata;
            std::ofstream(field) << Json{{"version", 1}, {"id", spec.at("id")}};
            fs::remove(path);
            BehaviorIndex native;
            native.Refresh(temp.Paths(), temp.CurrentEvents());
            CHECK(native.issues.empty() && native.nativeOnly.contains("Momotaro"));
            auto actor = native.characters.at("Momotaro");
            CHECK(actor.stateGraph.empty() && native.assignments.at(actor.id) == "Momotaro");
            auto redirected = actor;
            redirected.stateGraph = "Ninja";
            CHECK(native.Id(redirected) == "Momotaro");
            try
            {
                BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), redirected, ninjaGraph, ninjaGraph);
                CHECK(false);
            }
            catch (const std::runtime_error&)
            {
            }
            auto graph = native.definitions.at("Momotaro");
            const auto original = graph;
            CHECK(!fs::exists(path));
            const auto patch = temp.game / "KitGear/BehaviorOverrides/Momotaro.json";
            graph.agent.detectionDistance = 25.f;
            try
            {
                BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, graph, original);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
            CHECK(!fs::exists(patch) && !fs::exists(path));
            graph = native.definitions.at("Momotaro");
            graph.states.front().implementation = "Lua";
            BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, graph, original, {}, {}, nullptr, true);
            native.Refresh(temp.Paths(), temp.CurrentEvents());
            CHECK(native.nativeOnly.contains("Momotaro") && !fs::exists(path) && fs::exists(patch));
            CHECK(native.Effective(actor).states.front().implementation == "Lua");
            CHECK(native.Effective(actor).transitions.size() == graph.transitions.size());
            CHECK(actor.stateGraph.empty());
            CHECK(native.definitions.at("Momotaro").states.front().implementation == "C++");
            const auto registry = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), actor).registry;
            CHECK(registry.offline && registry.nativeGraphs.at("Momotaro") == original);
            auto other = actor;
            other.id = "Another";
            other.stateGraph = "Momotaro";
            CHECK(native.Effective(other).states.front().implementation == "C++");
            try
            {
                BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, graph, original, {}, {}, nullptr, true);
                CHECK(false);
            }
            catch (const std::runtime_error&)
            {
            }
            try
            {
                native.Save(temp.Paths(), temp.CurrentEvents(), registry.nativeGraphs.at("Momotaro"), false);
                CHECK(false);
            }
            catch (const std::runtime_error&)
            {
            }
            BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, registry.nativeGraphs.at("Momotaro"), graph);
            CHECK(!fs::exists(patch));
            std::ofstream(path) << "{";
            native.Refresh(temp.Paths(), temp.CurrentEvents());
            CHECK(!native.issues.empty() && native.nativeOnly.contains("Momotaro"));
            fs::remove(path);
        }
        {
            auto actor = ninja;
            auto graph = ninjaGraph;
            auto& params = graph.states.front().parameters;
            params = {{"followDistance", 10.9f}, {"stopDistance", 8.9f}, {"returnDistance", 4}, {"maxLeaderDistance", 20}};
            const auto save = [&] { BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, graph, ninjaGraph); };
            const auto file = temp.game / "KitGear/StateGraphs/Ninja.json";
            try
            {
                save();
                CHECK(false);
            }
            catch (const std::invalid_argument& e)
            {
                CHECK(std::string(e.what()).find("合流") != std::string::npos);
            }
            CHECK(rt::DefinitionJson(rt::ReadDefinition(file)) == rt::DefinitionJson(ninjaGraph));
            params["returnDistance"] = 12;
            params["maxLeaderDistance"] = 12;
            try
            {
                ValidateCharacterGraph(kit, actor, graph);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
            params["maxLeaderDistance"] = 18;
            save();
            CHECK(rt::DefinitionJson(rt::ReadDefinition(file)) == rt::DefinitionJson(graph));
            graph.states.push_back(graph.states.front());
            graph.states.back().id = "FollowAgain";
            graph.states.back().parameters["returnDistance"] = 13;
            try
            {
                ValidateCharacterGraph(kit, actor, graph);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
        }
        BehaviorIndex check;
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        // More → New from preset: a draft never mutates the assigned graph.
        auto actor = check.characters.at("Ninja");
        const auto before = check.definitions.at(actor.stateGraph);
        auto preset = toy::kit::CompanionStateMachine{}.Build(actor.stateGraph);
        preset.states.front().parameters["followSpeed"] = 5.f;
        BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), actor, preset, before, {}, temp.Characters(), &check.characters.at("Ninja"), false);
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        CHECK(check.issues.empty() && actor.stateGraph != "Ninja");
        CHECK(check.characters.at("Ninja").stateGraph == actor.stateGraph);
        CHECK(check.definitions.at("Ninja") == before);
        CHECK(check.definitions.at(actor.stateGraph).states.front().parameters.at("followSpeed") == 5.f);
        CHECK(check.definitions.at(actor.stateGraph).states.at(2).id == "Return");
        // Initial creation uses the same definition and does not require a previous graph.
        auto fresh = check.characters.at("Master");
        fresh.id = "NewPatrol";
        auto patrol = toy::kit::NpcPatrolStateMachine{}.Build(fresh.id);
        BehaviorDraft{}.Save(temp.Paths(), temp.CurrentEvents(), fresh, patrol, {}, {}, temp.Characters());
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        CHECK(check.issues.empty() && check.characters.at(fresh.id).stateGraph == fresh.id);
        CHECK(check.definitions.at(fresh.id).initial == "Patrol");
        auto orc = check.characters.at("Orc");
        auto guard = check.definitions.at("Orc");
        auto dino = check.definitions.at("Dino");
        // 一時プロジェクト内でのみ編集用の共有 Lua を作成する。
        const auto scripts = temp.game / "KitGear/Scripts/Behaviors";
        rt::BehaviorDeclaration sharedBattle;
        sharedBattle.id = "Trial.SharedBattle";
        sharedBattle.spec.requiredActions = {"ToyKit.Chase"};
        std::ofstream(scripts / "SharedBattle.json") << rt::BehaviorDeclarationJson(sharedBattle);
        std::ofstream(scripts / "SharedBattle.lua")
            << R"(return {onTick = function(self, ctx) ctx:request("ToyKit.Chase") end})";
        guard.states.at(1).behavior = dino.states.at(1).behavior = sharedBattle.id;
        rt::WriteDefinition(temp.Paths(), guard, &check.definitions.at("Orc"));
        rt::WriteDefinition(temp.Paths(), dino, &check.definitions.at("Dino"));
        const auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), orc);
        auto& registry = resolver.registry;
        BehaviorDraft edits;
        // 共有 Lua の分離を検証するため、一時プロジェクトに共有元の別個体を作る。
        auto shared = orc;
        shared.id = "SharedGuard";
        auto sharedGraph = guard;
        sharedGraph.id = shared.id;
        shared.stateGraph = shared.id;
        rt::WriteDefinition(temp.Paths(), sharedGraph);
        toy::kit::character::SaveCharacter(temp.Paths(), temp.Characters(), shared);
        auto battle = guard.states[1].behavior;
        auto spec = registry.behaviors.at(battle);
        auto text = ReadScript(game_entry::ProjectData(temp.game), spec.script);
        edits.Edit(battle, spec, text, text + "\n-- Orc");
        edits.Save(temp.Paths(), temp.CurrentEvents(), orc, guard, guard);
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        CHECK(check.issues.empty() && check.characters.at("Dino").stateGraph == "Dino");
        CHECK(check.characters.at("Orc").stateGraph == "Orc");
        CHECK(check.definitions.at("Dino") == dino);
        // 他の敵も使う元の Lua は残し、編集した Orc だけを複製先に向ける。
        CHECK(ReadScript(game_entry::ProjectData(temp.game), spec.script) == text);
        const auto edited = check.definitions.at("Orc").states.at(1).behavior;
        CHECK(edited != battle);
        const auto updated = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), orc).registry;
        CHECK(ReadScript(game_entry::ProjectData(temp.game), updated.behaviors.at(edited).script).ends_with("-- Orc"));
        CHECK(check.definitions.at("Orc").states.back().behavior == "ToyKit.Inactive");
        // Model a pre-migration project without keeping shared definitions in the sample.
        orc.stateGraph = "Dino";
        toy::kit::character::SaveCharacter(temp.Paths(), temp.Characters(), orc, &check.characters.at("Orc"));
        auto legacy = check.definitions.at("Dino");
        BehaviorDraft isolate;
        const auto oldBattle = legacy.states[1].behavior;
        isolate.Edit(oldBattle, registry.behaviors.at(oldBattle), text, text + "\n-- private battle");
        isolate.Save(temp.Paths(), temp.CurrentEvents(), orc, legacy, dino, {}, temp.Characters(), &orc);
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        CHECK(check.issues.empty() && check.characters.at("Orc").stateGraph != "Dino");
        CHECK(check.definitions.at("Dino") == dino);
        CHECK(ReadScript(game_entry::ProjectData(temp.game), spec.script) == text);
        auto isolated = check.definitions.at(orc.stateGraph).states[1].behavior;
        auto isolatedRegistry = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), orc).registry;
        CHECK(ReadScript(game_entry::ProjectData(temp.game), isolatedRegistry.behaviors.at(isolated).script).ends_with("-- private battle"));
        BehaviorDraft bunny;
        auto id = bunny.Copy(temp.Paths(), "Trial_Roam", resolver, "ToyKit.Preset.WanderAndFlee");
        CHECK(bunny.scripts.at(id).draftSource->find("require(") == std::string::npos);
        auto trial = check.characters.at("Dino");
        auto graph = check.definitions.at(trial.stateGraph);
        const auto initial = graph;
        BehaviorDraft convert;
        auto& state = graph.states.front();
        state.behavior = convert.Copy(temp.Paths(), "Dino_Test", resolver, "ToyKit.Preset.Wander");
        // 複製先と同名のローカル補助ファイルがあっても標準 Utility を使う。
        std::ofstream(temp.game / "KitGear/Scripts/Behaviors/Random.lua") << "error('wrong module')";
        CHECK(convert.scripts.at(state.behavior).draftSource->find("ToyKit.Utilities.Random") != std::string::npos);
        auto previewRegistry = resolver;
        convert.Apply(previewRegistry.registry);
        CHECK(ResolveBehavior(previewRegistry, state, trial.id)->PrepareEnter().empty());
        state.parameters = {{"radius", 7}};
        convert.Save(temp.Paths(), temp.CurrentEvents(), trial, graph, initial);
        check.Refresh(temp.Paths(), temp.CurrentEvents());
        CHECK(check.issues.empty() && check.definitions.at(trial.stateGraph).states.front().parameters.at("radius") == 7);
        auto reloadedResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), trial);
        auto& reloaded = reloadedResolver.registry;
        auto result = reloaded.behaviors.at(state.behavior);
        CHECK(ResolveBehavior(reloadedResolver, state, trial.id)->PrepareEnter().empty());
        CHECK(result.fields.at("radius").unit == "m" && result.defaults.at("radius") == 4);
        CHECK(result.requiredActions == registry.behaviors.at("ToyKit.Preset.Wander").requiredActions);
        CHECK(result.actionSlots == registry.behaviors.at("ToyKit.Preset.Wander").actionSlots);
        CHECK(!result.preset && result.parameterSchema == "ToyKit.Preset.Wander");
        graph.states.front().parameters["waitMin"] = 10;
        try
        {
            check.Validate(temp.Paths(), temp.CurrentEvents(), trial, graph);
            CHECK(false);
        }
        catch (const std::runtime_error&)
        {
        }
        // テンプレートは登録済みのプリセットにはならず、保存時だけゲームのペアを作る。
        CHECK(LuaTemplates().size() == 6);
        for (std::size_t i = 0; i < LuaTemplates().size(); ++i)
        {
            const auto name = "From" + LuaTemplates()[i].name;
            auto spec = LoadLuaTemplate(temp, i);
            CHECK(spec.requiredActions.empty() == (i == 0));
            CHECK(!spec.ParameterIssue(spec.defaults));
            for (const auto& [key, value] : spec.defaults)
            {
                CHECK(spec.draftSource->find("ctx:param(\"" + key + "\")") != std::string::npos);
            }
            if (spec.defaults.contains("walkChance"))
            {
                CHECK(spec.ParameterIssue({{"walkChance", 2}}));
                spec.defaults["walkChance"] = .75f;
            }
            auto next = check.definitions.at(trial.stateGraph);
            const auto baseline = next;
            auto& row = next.states.front();
            row.parameters.clear();
            BehaviorDraft draft;
            row.behavior = draft.Add(temp.Paths(), name, spec, *spec.draftSource);
            const auto folder = temp.game / "KitGear/Scripts/Behaviors";
            CHECK(!fs::exists(folder / (name + ".json")) && !fs::exists(folder / (name + ".lua")));
            auto previewResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), trial);
            auto& preview = previewResolver.registry;
            draft.Apply(preview);
            ValidateCharacterGraph(preview, trial, next);
            CHECK(ResolveBehavior(previewResolver, row, trial.id)->PrepareEnter().empty());
            draft.Save(temp.Paths(), temp.CurrentEvents(), trial, next, baseline);
            check.Refresh(temp.Paths(), temp.CurrentEvents());
            CHECK(check.issues.empty());
            CHECK(check.definitions.at(trial.stateGraph).states.front().behavior == row.behavior);
            const auto savedResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(temp.game), trial);
            auto& saved = savedResolver.registry;
            const auto& actual = saved.behaviors.at(row.behavior);
            CHECK(!actual.preset && !actual.draftSource && actual.description == spec.description);
            CHECK(actual.defaults == spec.defaults && actual.fields.size() == spec.fields.size());
            CHECK(actual.requiredActions == spec.requiredActions);
            CHECK(ReadScript(game_entry::ProjectData(temp.game), actual.script) == *spec.draftSource);
            CHECK(ResolveBehavior(savedResolver, row, trial.id)->PrepareEnter().empty());
        }
    }
    auto original = rt::DefinitionJson(d);
    guide.id = "SecondGuide";
    toy::kit::character::SaveCharacter(project.Paths(), project.Characters(), guide);
    index.Refresh(project.Paths(), project.CurrentEvents());
    CHECK(index.users.at(d.id).size() == 2);
    d.id = "Copy";
    index.Save(project.Paths(), project.CurrentEvents(), d, false);
    CHECK(rt::DefinitionJson(index.definitions.at("TestGreeting")) == original);
    CHECK(index.definitions.contains("Copy"));
    d.states[1].parameters["watchScale"] = 2;
    d.transitions[0].trigger = rt::TransitionTrigger::Event;
    d.transitions[0].name = "Test.LowHP";
    d.transitions[0].operation = rt::Operation::Push;
    d.transitions[1].operation = rt::Operation::Pop;
    d.transitions[1].to.clear();
    try { index.Save(project.Paths(), project.CurrentEvents(), d, true); CHECK(false); }
    catch (const std::invalid_argument&) {}
    toy::kit::EventFile events;
    events.Open(project.game / "KitGear/Events.json");
    events.data.events.push_back({"Test.LowHP"});
    events.Save(project.Paths());
    const auto encoded = rt::DefinitionJson(d);
    CHECK(encoded.find("Event:Test.LowHP") == std::string::npos);
    CHECK(rt::ParseDefinition(encoded, d.id).transitions.front() == d.transitions.front());
    try
    {
        rt::ParseDefinition(R"({"version":1,"id":"Old","initial":"A","states":[
            {"id":"A","behavior":"ToyKit.Inactive"},{"id":"B","behavior":"ToyKit.Inactive"}],
            "transitions":[{"from":"A","to":"B","condition":"Event:Test.LowHP"}]})", "Old");
        CHECK(false);
    }
    catch (const std::invalid_argument&) {}
    index.Save(project.Paths(), project.CurrentEvents(), d, true);
    CHECK(rt::DefinitionJson(index.definitions.at("Copy")) == rt::DefinitionJson(d));
    CHECK(rt::DefinitionJson(index.definitions.at("TestGreeting")) == original);
    bool rejected = false;
    try
    {
        index.Save(project.Paths(), project.CurrentEvents(), d, false);
    }
    catch (const std::exception&)
    {
        rejected = true;
    }
    CHECK(rejected);
    guide.stateGraph = d.id;
    index.Validate(project.Paths(), project.CurrentEvents(), guide, d);
    auto badEvent = d;
    badEvent.transitions.front().name = "bad name";
    try
    {
        index.Validate(project.Paths(), project.CurrentEvents(), guide, badEvent);
        CHECK(false);
    }
    catch (const std::exception&)
    {
    }
    fs::remove(project.game / "KitGear/StateGraphs/TestGreeting.json");
    index.Refresh(project.Paths(), project.CurrentEvents());
    CHECK(index.issues.size() == 2);
    {
        const Project source{dir / "Other"};
        index.Refresh(source.Paths(), source.CurrentEvents());
    }
    CHECK(index.users.empty() && index.characters.empty() && index.definitions.empty());
}
